// e3d/pipeline/renderer.hpp — o renderizador, parametrizado pelas políticas.
//
// ESTRUTURA DO QUADRO, e por que ela é assim:
//
//   begin_frame()   geometria da cena INTEIRA, uma vez
//                   -> ordenação global, se a política de visibilidade pedir
//   draw_band()     rasterização, uma vez por banda
//
// A separação existe porque as duas etapas têm periodicidades diferentes. Rodar
// a geometria dentro do laço de bandas — que é o que o provisório da F3 fazia —
// transformaria seis bandas em seis transformações da malha inteira. E o
// algoritmo do pintor precisa de ordenação GLOBAL: ordenar dentro de cada banda
// daria uma ordem por faixa, que não é a mesma coisa.
//
// Toda a memória é do chamador (R4). Nada aqui aloca.
#pragma once

#include <cstdint>

#include "e3d/core/assert.hpp"
#include "e3d/core/depth.hpp"
#include "e3d/core/framebuffer.hpp"
#include "e3d/core/mesh.hpp"
#include "e3d/pipeline/geometry.hpp"
#include "e3d/pipeline/cull.hpp"
#include "e3d/raster/sink.hpp"
#include "e3d/shade/light.hpp"
#include "e3d/raster/tri.hpp"

namespace e3d {

// Sink que combina visibilidade e sombreamento — o padrão central do PLANO.md.
//
// Os dois `if constexpr` são o que fazem o custo desaparecer: com paint order a
// profundidade interpolada nem chega a ser calculada, e o teste some. O binário
// do paint order não contém vestígio do z-buffer (R3).
template <class Cfg>
struct FragmentSink {
    using S = typename Cfg::Scalar;

    Framebuffer*                      fb  = nullptr;
    typename Cfg::Visibility::Buffer* vis = nullptr;
    typename Cfg::Shader              shader{};
    const RasterTri<S>*               tri = nullptr;

    void begin(const RasterTri<S>& t) noexcept {
        tri = &t;
        shader.begin(t);
    }

    inline void emit(int x, int y, const std::int32_t w[3]) noexcept {
        if constexpr (Cfg::Visibility::kDepthTest) {
            const Depth z = to_depth<S>(interpolate_depth(*tri, w));
            if (!vis->test_and_write(x, y, z)) return;
        }
        fb->plot(x, y, shader.shade(*tri, w));
    }
};

// Ordenação por profundidade de centróide, do mais distante ao mais próximo.
//
// Heapsort: O(n log n) como o documento (§2.2.2) analisa, no lugar, sem
// recursão e sem alocação — as três coisas importam no alvo. Uma ordenação por
// raia sobre a chave de 16 bits seria O(n) e é uma otimização óbvia, mas mudaria
// a complexidade que o documento usa na comparação com o z-buffer; fica como
// discussão para o Cap. 6, não como atalho silencioso aqui.
//
// PENEIRAMENTO COM BURACO. O elemento que desce fica numa variável local, com a
// chave calculada uma vez; a cada nível, o filho escolhido sobe para o buraco, e
// o elemento só é escrito no fim. As comparações são exatamente as da versão
// com trocas — a permutação final é a mesma, bit a bit —, mas cada nível custa
// uma cópia de ScreenTri em vez de três, e a chave do elemento que desce não é
// recalculada. Medido no alvo, na cena Modelo, a versão com trocas custava
// 4,2 ms por quadro.
template <class S>
void sort_back_to_front(ScreenTri<S>* tris, int n) noexcept {
    // Soma dos z dos vértices: proporcional ao z do centróide, e a constante 1/3
    // não altera a ordem. Maior z = mais distante = desenhado primeiro.
    auto key = [](const ScreenTri<S>& t) noexcept {
        return t.pos[0].z + t.pos[1].z + t.pos[2].z;
    };

    // A heap é ordenada pelo MENOR z na raiz, para que as extrações sucessivas
    // deixem o array em ordem decrescente — o mais distante na frente. `item`
    // desce a partir de `buraco`, dentro de [0, fim).
    auto sift = [&](int buraco, int fim, const ScreenTri<S>& item) noexcept {
        const S k = key(item);
        for (;;) {
            const int e    = 2 * buraco + 1;
            const int d    = e + 1;
            int       alvo = -1;  // -1: o próprio item é o menor
            S         ka   = k;
            if (e < fim) {
                const S ke = key(tris[e]);
                if (ke < ka) alvo = e, ka = ke;
            }
            if (d < fim && key(tris[d]) < ka) alvo = d;
            if (alvo < 0) break;
            tris[buraco] = tris[alvo];
            buraco       = alvo;
        }
        tris[buraco] = item;
    };

    for (int i = n / 2 - 1; i >= 0; --i) {
        const ScreenTri<S> item = tris[i];
        sift(i, n, item);
    }
    for (int fim = n - 1; fim > 0; --fim) {
        const ScreenTri<S> item = tris[fim];
        tris[fim]               = tris[0];
        sift(0, fim, item);
    }
}

struct RenderStats {
    GeometryStats geometry;
    int           rasterized = 0;  // triângulos armazenados para rasterizar
    int           degenerate = 0;  // rejeitados por área nula em espaço de tela
    int           overflow   = 0;  // não couberam no buffer de triângulos
    int           setups     = 0;  // setups de rasterização (soma sobre as bandas)

    void reset() noexcept { *this = RenderStats{}; }
};

template <class Cfg>
class Renderer {
public:
    using S      = typename Cfg::Scalar;
    using Raster = typename Cfg::Raster;

    // Buffers do chamador. `depth` só é usado quando a política o exige — com
    // paint order o ponteiro pode ser nulo e nada é lido. `intensity`, do mesmo
    // modo, só existe no sombreamento por vértice: é onde a iluminação de cada
    // vértice fica guardada entre o estágio de vértices e a montagem dos
    // triângulos, que a leem por índice.
    struct Buffers {
        CameraVertex<S>* vertices     = nullptr;
        ScreenTri<S>*    triangles    = nullptr;
        int              tri_capacity = 0;
        Depth*           depth        = nullptr;  // largura * altura_da_banda
        S*               intensity    = nullptr;  // um por vértice (Gouraud)
    };

    explicit Renderer(const Buffers& b) noexcept : buf_(b) {}

    // Geometria da cena inteira + ordenação. Uma vez por quadro.
    void begin_frame(const MeshView<S>& mesh, const Mat4<S>& modelview,
                     const Mat4<S>& projection, int screen_w, int screen_h,
                     const Lighting<S>& lighting, RenderStats& stats) noexcept {
        count_ = 0;

        // AQUI mora a diferença entre os dois níveis do fator "Sombreamento"
        // (documento, §2.3.1 e §2.3.2):
        //
        //   plano    UMA avaliação da eq. 2 por face, no centróide, com a normal
        //            da face, e só nas faces que sobrevivem ao culling. Todos os
        //            pixels recebem o mesmo valor.
        //   Gouraud  UMA avaliação por VÉRTICE, com a normal do vértice, no
        //            estágio de vértices. Os triângulos leem os valores por
        //            índice, e o valor varia por pixel, por interpolação.
        //
        // Nos dois casos a equação é avaliada antes da rasterização, nunca por
        // pixel — é o de Phong que avaliaria por pixel, e está fora do escopo
        // (§4.2). Iluminar o Gouraud por canto de triângulo, e não por vértice,
        // repetiria cada avaliação em todos os triângulos que compartilham o
        // vértice: seis vezes na esfera e no bule.
        if constexpr (Cfg::Shader::kPerVertex) {
            E3D_ASSERT(buf_.intensity != nullptr);
            transform_vertices(mesh, modelview, buf_.vertices);
            for (std::uint16_t i = 0; i < mesh.vertex_count; ++i) {
                buf_.intensity[i] =
                    illuminate(lighting, buf_.vertices[i].pos, buf_.vertices[i].normal);
            }
        } else {
            transform_positions(mesh, modelview, buf_.vertices);
        }

        for (std::uint16_t t = 0; t < mesh.triangle_count; ++t) {
            const std::uint16_t    ia = mesh.index(t, 0);
            const std::uint16_t    ib = mesh.index(t, 1);
            const std::uint16_t    ic = mesh.index(t, 2);
            const CameraVertex<S>& va = buf_.vertices[ia];
            const CameraVertex<S>& vb = buf_.vertices[ib];
            const CameraVertex<S>& vc = buf_.vertices[ic];
            ++stats.geometry.submitted;

            // O culling vem ANTES da iluminação da face: uma face descartada não
            // precisa de cor. A normal da face, quando as duas etapas a usam, é
            // calculada uma vez só.
            [[maybe_unused]] Vec3<S> nf{};
            if constexpr (Cfg::kBackfaceCull || !Cfg::Shader::kPerVertex) {
                nf = face_normal(va.pos, vb.pos, vc.pos);
            }
            if constexpr (Cfg::kBackfaceCull) {
                // O mesmo critério de is_backface (cull.hpp), sobre a mesma normal.
                if (dot(nf, va.pos) >= ScalarTraits<S>::zero()) {
                    ++stats.geometry.culled;
                    continue;
                }
            }

            S inten[3];
            if constexpr (Cfg::Shader::kPerVertex) {
                inten[0] = buf_.intensity[ia];
                inten[1] = buf_.intensity[ib];
                inten[2] = buf_.intensity[ic];
            } else {
                const S       terco = ScalarTraits<S>::recip(ScalarTraits<S>::from_int(3));
                const Vec3<S> centro{(va.pos.x + vb.pos.x + vc.pos.x) * terco,
                                     (va.pos.y + vb.pos.y + vc.pos.y) * terco,
                                     (va.pos.z + vb.pos.z + vc.pos.z) * terco};
                // Normal da FACE, não a média das dos vértices: é isso que
                // produz o aspecto facetado característico (§2.3.1).
                const S valor = illuminate(lighting, centro, normalize(nf));
                inten[0] = inten[1] = inten[2] = valor;
            }

            ScreenTri<S> out[kMaxTrisPerInput];
            const int    n = project_triangle<S>(va, vb, vc, inten, projection, screen_w,
                                                 screen_h, out, stats.geometry);

            for (int i = 0; i < n; ++i) {
                // Degenerados são detectados aqui, em coordenadas de subpixel —
                // as mesmas que o rasterizador vai usar. Detectar em espaço de
                // tela contínuo deixaria passar triângulos que a quantização
                // para 1/16 de pixel achata em um segmento.
                if (screen_area2(out[i]) == 0) {
                    ++stats.degenerate;
                    continue;
                }
                if (count_ >= buf_.tri_capacity) {
                    ++stats.overflow;
                    continue;
                }
                out[i].face              = t;
                buf_.triangles[count_++] = out[i];
            }
        }

        if constexpr (Cfg::Visibility::kNeedsSort) {
            sort_back_to_front(buf_.triangles, count_);
        }
        stats.rasterized = count_;
    }

    // Rasteriza a banda. `setup` recebe (shader, ScreenTri) e prepara o
    // sombreamento do triângulo — é onde a cor ou o material da face entra.
    template <class ShaderSetup>
    void draw_band(Framebuffer& fb, RenderStats& stats, ShaderSetup&& setup) noexcept {
        typename Cfg::Visibility::Buffer vis;
        if constexpr (Cfg::Visibility::kDepthTest) {
            vis.attach(buf_.depth, fb.w, fb.h, fb.y0);
            vis.clear();
        }

        FragmentSink<Cfg> sink;
        sink.fb  = &fb;
        sink.vis = &vis;

        const S band_top    = ScalarTraits<S>::from_int(fb.y0);
        const S band_bottom = ScalarTraits<S>::from_int(fb.y_end());

        for (int i = 0; i < count_; ++i) {
            const ScreenTri<S>& st = buf_.triangles[i];

            // Rejeição vertical barata, antes do setup completo. É a forma
            // mínima do binning que a F6 vai desenvolver: sem ela, cada
            // triângulo pagaria o setup uma vez por banda, e não uma vez por
            // banda que ele realmente toca.
            if (st.max_y() < band_top || st.min_y() >= band_bottom) continue;

            RasterTri<S> rt;
            if (!setup_raster_tri(st, rt)) continue;
            if constexpr (Cfg::Visibility::kDepthTest || Cfg::Shader::kPerVertex) {
                prepare_barycentric(rt);  // só quem interpola paga a divisão
            }
            ++stats.setups;

            setup(sink.shader, st);
            sink.begin(rt);
            Raster::template rasterize<S>(rt, fb, sink);
        }
    }

    int triangle_count() const noexcept { return count_; }

private:
    // Área com sinal (dobrada) em subpixel, sem montar o RasterTri inteiro.
    static std::int64_t screen_area2(const ScreenTri<S>& t) noexcept {
        const std::int32_t x0 = ScalarTraits<S>::to_subpixel(t.pos[0].x);
        const std::int32_t y0 = ScalarTraits<S>::to_subpixel(t.pos[0].y);
        const std::int32_t x1 = ScalarTraits<S>::to_subpixel(t.pos[1].x);
        const std::int32_t y1 = ScalarTraits<S>::to_subpixel(t.pos[1].y);
        const std::int32_t x2 = ScalarTraits<S>::to_subpixel(t.pos[2].x);
        const std::int32_t y2 = ScalarTraits<S>::to_subpixel(t.pos[2].y);
        return orient2d(x0, y0, x1, y1, x2, y2);
    }

    Buffers buf_;
    int     count_ = 0;
};

}  // namespace e3d

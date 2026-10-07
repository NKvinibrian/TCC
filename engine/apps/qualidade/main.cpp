// app de QUALIDADE VISUAL — a métrica que o tempo e a memória não capturam.
//
// A Introdução do documento define qualidade aceitável como "ausência de
// artefatos que descaracterizem as formas". Aqui ela vira número: para cada
// uma das 32 configurações, em cada cena, cada quadro da órbita completa é
// comparado pixel a pixel com o da configuração de REFERÊNCIA de mesmo
// sombreamento — z-buffer, float, função de aresta, culling ligado —, que é a
// renderização correta por construção.
//
// POR QUE NO HOST. A verificação por CRC-32 (E3D_CHECKSUM no alvo, --crc no
// demo) mostrou que host e ESP32 produzem o mesmo quadro, bit a bit, nas duas
// aritméticas: o que se mede aqui é o que o painel mostra. Medir no alvo
// exigiria transferir 150 KB por quadro pela serial, 512 quadros por binário.
//
// POR QUE O SOMBREAMENTO NÃO TEM REFERÊNCIA CRUZADA. Plano e Gouraud diferem
// por projeto — essa diferença é o nível de qualidade que o fator escolhe, não
// um erro. A suavidade de cada um é caracterizada à parte, pelas métricas de
// vizinhança (pares iguais e saltos), que distinguem o facetado do contínuo.
//
// Saída: um CSV, uma linha por configuração e cena.
//
// Uso:
//     e3d_qualidade [saida.csv]                      (padrão: dados/qualidade.csv)
//     e3d_qualidade --dump <cena 0-3> <quadro> <prefixo>   imagens de diagnóstico
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "e3d/config.hpp"
#include "e3d/core/band_renderer.hpp"
#include "e3d/math/fixed.hpp"
#include "e3d/pipeline/renderer.hpp"
#include "e3d/raster/edge_function.hpp"
#include "e3d/raster/scanline.hpp"
#include "e3d/scenes/registry.hpp"
#include "e3d/shade/flat.hpp"
#include "e3d/shade/gouraud.hpp"
#include "e3d/shade/light.hpp"
#include "e3d/visibility/paint_order.hpp"
#include "e3d/visibility/z_buffer.hpp"
#include "headless/headless_display.hpp"
#include "headless/ppm.hpp"

using namespace e3d;

namespace {

constexpr std::int16_t kW     = 320;
constexpr std::int16_t kH     = 240;
constexpr Color        kFundo = rgb(12, 14, 20);  // o mesmo do alvo e dos testes
constexpr int          kSalto = 32;               // limiar de "salto" entre vizinhos
// Altura da faixa do alvo. A imagem não depende dela (test_band_renderer); aqui
// ela só define o que conta como faixa vazia.
constexpr int          kFaixa = Config::kBandHeight;

template <class Esc, class Ras, class Vis, template <class> class Sh, bool kCull>
struct Cfg {
    using Scalar     = Esc;
    using Raster     = Ras;
    using Visibility = Vis;
    using Shader     = Sh<Esc>;
    static constexpr bool kBackfaceCull = kCull;
};

// Um quadro da cena, em quadro inteiro (banda = altura da tela). A invariância
// em relação à altura da banda é garantida por test_band_renderer, então o
// quadro aqui é o mesmo que o alvo monta em 15 faixas de 16 linhas.
template <class C>
class Quadro {
    using S = typename C::Scalar;
    using T = ScalarTraits<S>;

public:
    explicit Quadro(scenes::Id id)
        : id_(id),
          mesh_(scenes::mesh_of<S>(id)),
          verts_(static_cast<std::size_t>(mesh_.vertex_count)),
          inten_(static_cast<std::size_t>(mesh_.vertex_count)),
          tris_(static_cast<std::size_t>(mesh_.triangle_count) * static_cast<std::size_t>(kMaxTrisPerInput)),
          depth_(static_cast<std::size_t>(kW) * kH),
          band_(static_cast<std::size_t>(kW) * kH),
          disp_(kW, kH) {}

    const Color* render(int frame) {
        const Camera<S> cam =
            scenes::camera_of<S>(id_, frame, T::from_float(static_cast<float>(kW) / kH));

        typename Renderer<C>::Buffers b;
        b.vertices     = verts_.data();
        b.triangles    = tris_.data();
        b.tri_capacity = static_cast<int>(tris_.size());
        b.depth        = depth_.data();
        b.intensity    = inten_.data();

        Renderer<C> r(b);
        RenderStats stats;
        r.begin_frame(mesh_, cam.view() * scenes::model_of<S>(id_, frame), cam.projection(), kW,
                      kH, default_lighting<S>(), stats);
        const scenes::Id id = id_;
        render_banded(disp_, band_.data(), kH, [&](Framebuffer& fb) {
            fb.clear(kFundo);
            r.draw_band(fb, stats, [id](typename C::Shader& sh, const ScreenTri<S>& st) {
                sh.base = scenes::color_of<S>(id, st.face);
            });
        });
        return disp_.pixels();
    }

private:
    scenes::Id                   id_;
    MeshView<S>                  mesh_;
    std::vector<CameraVertex<S>> verts_;
    std::vector<S>               inten_;
    std::vector<ScreenTri<S>>    tris_;
    std::vector<Depth>           depth_;
    std::vector<Color>           band_;
    headless::HeadlessDisplay    disp_;
};

// Maior diferença entre canais, na escala de 8 bits. Um LSB do verde de 6 bits
// vale 4 ou 5; um do vermelho ou do azul de 5 bits, 8 ou 9 — a expansão de
// 565 para 888 replica os bits altos nos baixos, e o degrau varia.
int delta(Color a, Color b) noexcept {
    std::uint8_t ra, ga, ba, rb, gb, bb;
    to_rgb888(a, ra, ga, ba);
    to_rgb888(b, rb, gb, bb);
    return std::max({std::abs(ra - rb), std::abs(ga - gb), std::abs(ba - bb)});
}

// Divergência FORTE: mais que um degrau de quantização em algum canal, medido
// na profundidade NATIVA do RGB565 (5, 6 e 5 bits). Separa dois fenômenos de
// natureza oposta que a contagem bruta mistura. Até um degrau está a
// quantização da iluminação — o ponto fixo arredonda a intensidade de uma face
// inteira para o degrau vizinho, o que toca milhares de pixels sem que nenhum
// mude de forma visível. Acima dele estão os pixels que trocaram de dono: o
// triângulo errado à frente (algoritmo do pintor) ou uma aresta deslocada de um
// pixel — os artefatos que "descaracterizam as formas".
//
// Na escala de 8 bits o limiar não teria valor único: um degrau do vermelho
// vale 8 ou 9 conforme o valor, e um limiar "> 8" contaria como forte uma face
// inteira a apenas um degrau de distância.
bool forte(Color a, Color b) noexcept {
    const int dr = std::abs(((a >> 11) & 0x1F) - ((b >> 11) & 0x1F));
    const int dg = std::abs(((a >> 5) & 0x3F) - ((b >> 5) & 0x3F));
    const int db = std::abs((a & 0x1F) - (b & 0x1F));
    return std::max({dr, dg, db}) > 1;
}

struct Acumulado {
    int    quadros     = 0;
    double soma_pct    = 0.0;  // % de pixels divergentes, somado sobre os quadros
    double soma_forte  = 0.0;  // % de pixels com divergência forte, idem
    double max_forte   = 0.0;
    int    com_forte   = 0;    // quadros com ao menos um pixel de divergência forte
    int    delta_max   = 0;
    double soma_iguais = 0.0;  // % de pares vizinhos idênticos (só pixels da cena)
    double soma_saltos = 0.0;  // % de pares vizinhos com salto > kSalto
    double soma_cob    = 0.0;  // % da tela ocupada pela cena (cobertura)
    double soma_vazias = 0.0;  // faixas do alvo sem nenhum pixel da cena
};

void acumular(const Color* img, const Color* ref, Acumulado& a) {
    const int n   = static_cast<int>(kW) * kH;
    int       div = 0, n_forte = 0, cobertos = 0;
    for (int i = 0; i < n; ++i) {
        cobertos += img[i] != kFundo;
        if (img[i] != ref[i]) {
            ++div;
            n_forte += forte(img[i], ref[i]);
            a.delta_max = std::max(a.delta_max, delta(img[i], ref[i]));
        }
    }
    a.soma_pct += 100.0 * div / n;
    const double pct_forte = 100.0 * n_forte / n;
    a.soma_forte += pct_forte;
    a.max_forte = std::max(a.max_forte, pct_forte);
    a.com_forte += n_forte > 0;
    a.soma_cob += 100.0 * cobertos / n;

    // Faixas sem nenhum pixel da cena. No alvo, o desenho delas é só a limpeza,
    // e a CPU espera a transferência da faixa anterior: é a parte da
    // apresentação que o DMA não consegue sobrepor.
    for (int y0 = 0; y0 < kH; y0 += kFaixa) {
        bool vazia = true;
        for (int i = y0 * kW; vazia && i < std::min(y0 + kFaixa, int{kH}) * kW; ++i)
            vazia = img[i] == kFundo;
        a.soma_vazias += vazia;
    }

    // Suavidade: pares horizontais em que os dois pixels pertencem à cena. O
    // facetado é POUCAS mudanças, GRANDES; o contínuo, muitas e pequenas — por
    // isso as duas medidas andam em sentidos opostos e se reportam juntas.
    int pares = 0, iguais = 0, saltos = 0;
    for (int y = 0; y < kH; ++y) {
        const Color* linha = img + y * kW;
        for (int x = 0; x + 1 < kW; ++x) {
            if (linha[x] == kFundo || linha[x + 1] == kFundo) continue;
            ++pares;
            const int d = delta(linha[x], linha[x + 1]);
            iguais += d == 0;
            saltos += d > kSalto;
        }
    }
    if (pares > 0) {
        a.soma_iguais += 100.0 * iguais / pares;
        a.soma_saltos += 100.0 * saltos / pares;
    }
    ++a.quadros;
}

// Mede uma configuração sobre a órbita completa contra a referência de mesmo
// sombreamento. A referência é renderizada de novo a cada configuração: custa o
// dobro de quadros, mas mantém cada medição independente das demais.
template <class C, template <class> class Sh>
void medir(scenes::Id id, std::FILE* out) {
    using Ref = Cfg<float, EdgeFunctionRaster, ZBuffer, Sh, true>;
    Quadro<Ref> ref(id);
    Quadro<C>   q(id);
    Acumulado   a;
    for (int f = 0; f < scenes::kOrbitFrames; ++f) {
        const Color* r = ref.render(f);
        acumular(q.render(f), r, a);
    }
    const double n = a.quadros;
    std::fprintf(out, "%s,%s,%s,%s,%s,%s,%d,%.4f,%.4f,%.4f,%.2f,%d,%.2f,%.3f,%.2f,%.3f\n",
                 scenes::name_of(id), ScalarTraits<typename C::Scalar>::name(),
                 C::Raster::name(), C::Visibility::name(), C::Shader::name(),
                 C::kBackfaceCull ? "on" : "off", a.quadros, a.soma_pct / n, a.soma_forte / n,
                 a.max_forte, 100.0 * a.com_forte / n, a.delta_max, a.soma_iguais / n,
                 a.soma_saltos / n, a.soma_cob / n, a.soma_vazias / n);
    std::fflush(out);
}

// As 16 combinações de um sombreamento. Escritas por extenso porque cada uma é
// um tipo distinto — é a mesma razão pela qual cada uma é um binário no alvo.
template <template <class> class Sh>
void por_sombreamento(scenes::Id id, std::FILE* out) {
#define E3D_M(E, R, V, C) medir<Cfg<E, R, V, Sh, C>, Sh>(id, out)
    E3D_M(float, EdgeFunctionRaster, ZBuffer, true);
    E3D_M(float, EdgeFunctionRaster, ZBuffer, false);
    E3D_M(float, EdgeFunctionRaster, PaintOrder, true);
    E3D_M(float, EdgeFunctionRaster, PaintOrder, false);
    E3D_M(float, ScanlineRaster, ZBuffer, true);
    E3D_M(float, ScanlineRaster, ZBuffer, false);
    E3D_M(float, ScanlineRaster, PaintOrder, true);
    E3D_M(float, ScanlineRaster, PaintOrder, false);
    E3D_M(fx16, EdgeFunctionRaster, ZBuffer, true);
    E3D_M(fx16, EdgeFunctionRaster, ZBuffer, false);
    E3D_M(fx16, EdgeFunctionRaster, PaintOrder, true);
    E3D_M(fx16, EdgeFunctionRaster, PaintOrder, false);
    E3D_M(fx16, ScanlineRaster, ZBuffer, true);
    E3D_M(fx16, ScanlineRaster, ZBuffer, false);
    E3D_M(fx16, ScanlineRaster, PaintOrder, true);
    E3D_M(fx16, ScanlineRaster, PaintOrder, false);
#undef E3D_M
}

// --- diagnóstico: ONDE as imagens diferem -----------------------------------
//
// Grava a referência, a alternativa e um mapa de divergência de um quadro. O
// mapa mostra a referência em cinza esmaecido e pinta de vermelho a divergência
// forte e de amarelo a de quantização — é o que separa, a olho, "o triângulo
// errado à frente" de "a mesma face um degrau mais escura".
template <class A, class B>
void dump_par(scenes::Id id, int frame, const std::string& prefixo, const char* nome) {
    Quadro<A>    qa(id);
    Quadro<B>    qb(id);
    const Color* pa = qa.render(frame);
    const Color* pb = qb.render(frame);
    const int    n  = static_cast<int>(kW) * kH;

    std::vector<Color> mapa(static_cast<std::size_t>(n));
    int                n_forte = 0, fraca = 0;
    for (int i = 0; i < n; ++i) {
        const auto k = static_cast<std::size_t>(i);
        if (pa[i] == pb[i]) {
            std::uint8_t r, g, b;
            to_rgb888(pa[i], r, g, b);
            const auto cinza = static_cast<std::uint8_t>(40 + (r + g + b) / 6);
            mapa[k]          = rgb(cinza, cinza, cinza);
        } else if (forte(pa[i], pb[i])) {
            mapa[k] = rgb(230, 20, 20);
            ++n_forte;
        } else {
            mapa[k] = rgb(250, 200, 0);
            ++fraca;
        }
    }
    headless::save_ppm((prefixo + "_" + nome + "_ref.ppm").c_str(), pa, kW, kH);
    headless::save_ppm((prefixo + "_" + nome + "_alt.ppm").c_str(), pb, kW, kH);
    headless::save_ppm((prefixo + "_" + nome + "_mapa.ppm").c_str(), mapa.data(), kW, kH);
    std::fprintf(stderr, "%-12s forte %5d px (%.3f%%)  quantização %5d px (%.3f%%)\n", nome,
                 n_forte, 100.0 * n_forte / n, fraca, 100.0 * fraca / n);
}

int dump(int cena, int frame, const std::string& prefixo) {
    if (cena < 0 || cena >= scenes::kSceneCount) return 1;
    const auto id = static_cast<scenes::Id>(cena);
    using RefF    = Cfg<float, EdgeFunctionRaster, ZBuffer, FlatShader, true>;
    using RefG    = Cfg<float, EdgeFunctionRaster, ZBuffer, GouraudShader, true>;
    dump_par<RefF, Cfg<fx16, EdgeFunctionRaster, ZBuffer, FlatShader, true>>(id, frame, prefixo,
                                                                              "fx16_flat");
    dump_par<RefG, Cfg<fx16, EdgeFunctionRaster, ZBuffer, GouraudShader, true>>(
        id, frame, prefixo, "fx16_gouraud");
    dump_par<RefF, Cfg<float, EdgeFunctionRaster, PaintOrder, FlatShader, true>>(id, frame,
                                                                                  prefixo, "pintor");
    dump_par<RefF, Cfg<float, EdgeFunctionRaster, PaintOrder, FlatShader, false>>(
        id, frame, prefixo, "pintor_semcull");
    dump_par<RefF, RefG>(id, frame, prefixo, "flat_gouraud");
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 5 && std::string(argv[1]) == "--dump") {
        return dump(std::atoi(argv[2]), std::atoi(argv[3]), argv[4]);
    }
    const char* caminho = argc > 1 ? argv[1] : "dados/qualidade.csv";
    std::FILE*  out     = std::fopen(caminho, "w");
    if (!out) {
        std::fprintf(stderr, "não foi possível abrir %s\n", caminho);
        return 1;
    }
    std::fprintf(out,
                 "cena,escalar,raster,vis,shade,cull,quadros,div_media_pct,forte_media_pct,"
                 "forte_max_pct,quadros_forte_pct,delta_max,pares_iguais_pct,saltos_pct,"
                 "cobertura_pct,faixas_vazias\n");

    const scenes::Id cenas[] = {scenes::Id::kCubo, scenes::Id::kEsfera, scenes::Id::kModelo,
                                scenes::Id::kComposta};
    for (scenes::Id id : cenas) {
        std::fprintf(stderr, "%s...\n", scenes::name_of(id));
        por_sombreamento<FlatShader>(id, out);
        por_sombreamento<GouraudShader>(id, out);
    }
    std::fclose(out);
    std::fprintf(stderr, "gravado em %s\n", caminho);
    return 0;
}

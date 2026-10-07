// e3d/pipeline/geometry.hpp — o estágio geométrico do pipeline.
//
// Ordem das etapas, e a razão de cada posição:
//
//   1. estágio de vértices   modelo -> câmera, UMA vez por vértice
//   2. backface culling      em espaço de câmera, ANTES da iluminação da face
//                            e da projeção
//   3. projeção              só nos triângulos sobreviventes
//   4. recorte no near       em clip space, antes da divisão
//   5. divisão perspectiva   clip -> NDC
//   6. viewport              NDC -> pixels
//
// A posição de (2) é a decisão que dá sentido à otimização: culling depois da
// projeção economizaria só a rasterização; aqui economiza também a iluminação
// por face, a projeção e o recorte. E a de (1) evita transformar de novo cada
// vértice compartilhado — num cubo indexado cada vértice pertence a dois
// triângulos, numa esfera a seis.
#pragma once

#include "e3d/core/mesh.hpp"
#include "e3d/math/mat.hpp"
#include "e3d/math/transform.hpp"
#include "e3d/pipeline/clip.hpp"
#include "e3d/pipeline/cull.hpp"

namespace e3d {

// Triângulo pronto para rasterizar: x, y em pixels e z em NDC (o que o z-buffer
// compara).
//
// SEM 1/w POR VÉRTICE. Ele existia aqui para a correção perspectiva de
// atributos, que é exigência da texturização (§2.4.2) — e a texturização está
// fora do escopo da implementação (§4.2). Nenhuma das 32 configurações o lê: as
// duas variantes de sombreamento interpolam intensidade linearmente em espaço de
// tela. Mantê-lo custaria 12 KB de SRAM na cena-modelo para nada.
//
// TAMANHO IMPORTA AQUI, e muito. Este é o único array cujo comprimento cresce
// com a cena: o renderizador guarda um destes por triângulo visível, e a
// cena-modelo do §4.6 tem 992. Cada escalar de três componentes custa ~12 KB de
// SRAM no alvo, contra um segmento estático de apenas 124.580 B — dos quais o
// runtime do Arduino já consome 22 KB. Foi por caber ou não caber que a normal
// e o 1/w saíram daqui; só permanece o que alguma das 32 configurações lê.
template <class S>
struct ScreenTri {
    Vec3<S>       pos[3];        // x, y em pixels; z em NDC
    S             intensity[3];  // iluminação avaliada no estágio de vértices
    // Índice do triângulo de origem na malha. Preservado porque a ordenação do
    // algoritmo do pintor embaralha o array, e o sombreamento ainda precisa
    // saber de que face o triângulo veio.
    std::uint16_t face = 0;

    // Extremos verticais em pixels, para rejeitar bandas sem fazer o setup
    // completo de rasterização.
    constexpr S min_y() const noexcept {
        const S a = pos[0].y < pos[1].y ? pos[0].y : pos[1].y;
        return a < pos[2].y ? a : pos[2].y;
    }
    constexpr S max_y() const noexcept {
        const S a = pos[0].y > pos[1].y ? pos[0].y : pos[1].y;
        return a > pos[2].y ? a : pos[2].y;
    }
};

// Um triângulo recortado por 5 planos vira um polígono de até 8 vértices, que
// em leque dá 6 triângulos.
inline constexpr int kMaxTrisPerInput = kMaxClipVertices - 2;

// Contadores por quadro. Alimentam o harness de medição: o efeito do backface
// culling é justamente a razão entre `culled` e `submitted` (documento, §2.7.3,
// "essa redução será medida experimentalmente").
struct GeometryStats {
    int submitted = 0;  // triângulos da malha
    int culled    = 0;  // descartados pelo backface culling
    int clipped   = 0;  // descartados inteiramente pelo recorte
    int emitted   = 0;  // triângulos de tela produzidos (pode passar de submitted)

    void reset() noexcept { *this = GeometryStats{}; }
};

// Etapa 1, só as posições. É o estágio de vértices do sombreamento plano, que
// ilumina a FACE e nunca lê a normal do vértice: transformá-la e normalizá-la
// custaria uma raiz quadrada e uma divisão por vértice, para nada.
template <class S>
void transform_positions(const MeshView<S>& mesh, const Mat4<S>& modelview,
                         CameraVertex<S>* out) noexcept {
    for (std::uint16_t i = 0; i < mesh.vertex_count; ++i) {
        out[i].pos = xyz(transform_point(modelview, mesh.vertices[i].pos));
    }
}

// Etapa 1. Transforma a malha inteira para espaço de câmera, uma vez.
// `out` é do chamador e precisa de mesh.vertex_count posições (R4).
template <class S>
void transform_vertices(const MeshView<S>& mesh, const Mat4<S>& modelview,
                        CameraVertex<S>* out) noexcept {
    for (std::uint16_t i = 0; i < mesh.vertex_count; ++i) {
        out[i].pos = xyz(transform_point(modelview, mesh.vertices[i].pos));
        // Direção (w = 0): imune à translação. Correto para transformações
        // rígidas e escala uniforme, que é o caso das cenas-teste deste trabalho.
        //
        // Normalizada AQUI, uma vez por vértice. A iluminação (§2.3.1) supõe
        // vetores unitários para que os produtos escalares sejam cossenos, e a
        // escala uniforme da matriz de modelo altera o comprimento. Normalizar
        // por triângulo custaria três raízes onde uma basta — num cubo indexado
        // cada vértice pertence a dois triângulos, numa esfera a seis.
        out[i].normal = normalize(transform_dir(modelview, mesh.vertices[i].normal));
    }
}

// Etapas 3 a 6, para um triângulo que já passou pelo culling. Devolve quantos
// triângulos de tela saíram (0 a kMaxTrisPerInput). `out` precisa de
// kMaxTrisPerInput posições.
template <class S>
int project_triangle(const CameraVertex<S>& a, const CameraVertex<S>& b,
                     const CameraVertex<S>& c, const S intensity[3],
                     const Mat4<S>& projection, int width, int height, ScreenTri<S>* out,
                     GeometryStats& stats) noexcept {
    using T = ScalarTraits<S>;

    ClipVertex<S> tri[3] = {{projection * point4(a.pos), intensity[0]},
                            {projection * point4(b.pos), intensity[1]},
                            {projection * point4(c.pos), intensity[2]}};

    ClipVertex<S> poly[kMaxClipVertices];
    const int     n = clip_polygon(tri, poly);
    if (n < 3) {
        ++stats.clipped;
        return 0;
    }

    // Projeta os vértices do polígono uma vez e monta o leque de triângulos a
    // partir deles: com n = 4 o vértice 0 entra nos dois triângulos, e dividir
    // duas vezes seria desperdício.
    Vec3<S> screen[kMaxClipVertices];
    for (int i = 0; i < n; ++i) {
        const S       inv_w = T::recip(poly[i].pos.w);
        const Vec3<S> ndc{poly[i].pos.x * inv_w, poly[i].pos.y * inv_w, poly[i].pos.z * inv_w};
        screen[i] = to_screen<S>(ndc, width, height);
    }

    // Leque a partir do vértice 0: (0,1,2), (0,2,3), ...
    const int tris = n - 2;
    for (int t = 0; t < tris; ++t) {
        const int i0 = 0, i1 = t + 1, i2 = t + 2;
        out[t].pos[0]    = screen[i0];
        out[t].pos[1]    = screen[i1];
        out[t].pos[2]    = screen[i2];
        out[t].intensity[0] = poly[i0].intensity;
        out[t].intensity[1] = poly[i1].intensity;
        out[t].intensity[2] = poly[i2].intensity;
    }
    stats.emitted += tris;
    return tris;
}

// Etapas 2 a 6, para um triângulo já iluminado. O renderizador não a usa — ele
// faz o culling antes de iluminar a face, para não iluminar o que vai
// descartar —, mas é a forma conveniente para os testes do estágio geométrico.
//
// kCull é parâmetro de template, não argumento: é um fator do experimento, e
// com ele falso o teste desaparece do binário em vez de virar um desvio.
template <class S, bool kCull>
int process_triangle(const CameraVertex<S>& a, const CameraVertex<S>& b,
                     const CameraVertex<S>& c, const S intensity[3],
                     const Mat4<S>& projection, int width, int height, ScreenTri<S>* out,
                     GeometryStats& stats) noexcept {
    ++stats.submitted;

    if constexpr (kCull) {
        if (is_backface(a.pos, b.pos, c.pos)) {
            ++stats.culled;
            return 0;
        }
    }
    return project_triangle(a, b, c, intensity, projection, width, height, out, stats);
}

}  // namespace e3d

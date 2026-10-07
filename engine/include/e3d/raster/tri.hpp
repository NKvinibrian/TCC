// e3d/raster/tri.hpp — representação e setup compartilhados pelos dois
// rasterizadores.
//
// POR QUE ESTE ARQUIVO EXISTE
// O fator "Rasterização" do experimento contrapõe o scanline clássico à
// travessia por função de aresta (documento, §4.2). Para que a comparação seja
// sobre a TRAVESSIA, e não sobre semântica de cobertura, as duas variantes
// precisam concordar em quais pixels pertencem ao triângulo. Se uma pintar meio
// pixel a mais na borda, a diferença de tempo medida inclui uma diferença de
// trabalho que não é o objeto de estudo (R6).
//
// Este arquivo fixa o contrato: subpixel Q28.4, amostragem no centro do pixel,
// regra top-left. Os dois rasterizadores partem daqui e diferem apenas em COMO
// varrem a região.
//
// SUBPIXEL Q28.4 (1/16 de pixel)
// Coordenadas de tela viram inteiros multiplicados por 16. Motivos:
//   - a cobertura passa a ser exatamente definida, sem comparação de float na
//     borda, o que é pré-requisito para as duas variantes coincidirem;
//   - o laço interno fica inteiro puro, sem divisão — a propriedade que o
//     documento (§2.2.1) destaca na função de aresta;
//   - e é independente do fator "Aritmética": float e Q16.16 convergem para a
//     mesma representação de tela aqui, de modo que aquele fator meça o que
//     declara medir — vetores, matrizes, transformações e projeção.
#pragma once

#include <cstdint>

#include "e3d/math/vec.hpp"
#include "e3d/pipeline/geometry.hpp"

namespace e3d {

inline constexpr int kSubBits = 4;                    // Q28.4
inline constexpr int kSubOne  = 1 << kSubBits;        // 16
inline constexpr int kSubHalf = kSubOne / 2;          // 8 = meio pixel

// Centro do pixel em coordenadas de subpixel. A amostragem no centro, e não no
// canto, é o que evita que triângulos adjacentes deixem falha ou pintem duas
// vezes a mesma coluna.
constexpr std::int32_t pixel_center(int p) noexcept {
    return static_cast<std::int32_t>(p) * kSubOne + kSubHalf;
}

template <class S>
struct RasterTri {
    std::int32_t x[3], y[3];  // Q28.4
    S            z[3];          // NDC, para o z-buffer (F4)
    S            intensity[3];  // iluminação por vértice (F5)

    // Coeficientes das funções de aresta. w_i corresponde ao vértice oposto i.
    std::int32_t step_x[3];  // variação de w_i ao avançar um pixel em x
    std::int32_t step_y[3];  // variação de w_i ao avançar um pixel em y
    std::int32_t bias[3];    // 0 em aresta top-left, -1 nas demais
    std::int32_t area2 = 0;  // sempre > 0 após a normalização de orientação

    // Recíproco de area2, para as coordenadas baricêntricas: cada pixel
    // multiplica em vez de dividir (ver sink.hpp). Preenchido por
    // prepare_barycentric, e só nas configurações que interpolam algo.
    typename ScalarTraits<S>::AreaRecip inv_area2{};
};

// Função de aresta de Pineda (documento, eq. 1). O sinal classifica p em
// relação à reta orientada a -> b.
constexpr std::int64_t orient2d(std::int32_t ax, std::int32_t ay, std::int32_t bx,
                                std::int32_t by, std::int32_t px, std::int32_t py) noexcept {
    return static_cast<std::int64_t>(bx - ax) * (py - ay) -
           static_cast<std::int64_t>(by - ay) * (px - ax);
}

// Regra top-left: decide a qual dos dois triângulos que compartilham uma aresta
// os pixels exatamente sobre ela pertencem.
//
// A propriedade que faz funcionar é a antissimetria: a aresta compartilhada
// aparece como (a,b) num triângulo e como (b,a) no outro, e o predicado é
// verdadeiro para exatamente um dos dois. Sem isso, ou aparece uma falha de um
// pixel entre triângulos vizinhos, ou a borda é pintada duas vezes — o que só se
// nota com transparência ou contando fragmentos, mas está errado nos dois casos.
constexpr bool is_top_left(std::int32_t ax, std::int32_t ay, std::int32_t bx,
                           std::int32_t by) noexcept {
    if (ay == by) return bx < ax;  // aresta horizontal: só uma das direções conta
    return by < ay;                // aresta "para cima" em coordenadas de tela
}

// Converte um triângulo de tela para a forma de rasterização.
//
// Devolve false quando o triângulo é degenerado (área nula). Triângulos
// degenerados aparecem naturalmente: uma face vista exatamente de perfil, ou um
// triângulo que o recorte reduziu a um segmento.
template <class S>
bool setup_raster_tri(const ScreenTri<S>& in, RasterTri<S>& out) noexcept {
    int ord[3] = {0, 1, 2};

    for (int i = 0; i < 3; ++i) {
        out.x[i] = ScalarTraits<S>::to_subpixel(in.pos[i].x);
        out.y[i] = ScalarTraits<S>::to_subpixel(in.pos[i].y);
    }

    std::int64_t area2 = orient2d(out.x[0], out.y[0], out.x[1], out.y[1], out.x[2], out.y[2]);
    if (area2 == 0) return false;

    // Orientação normalizada para área positiva. Necessário porque com o fator
    // "backface culling" DESLIGADO os triângulos de trás chegam aqui com a
    // orientação invertida, e o teste de cobertura precisa de um sinal único.
    if (area2 < 0) {
        const std::int32_t tx = out.x[1];
        const std::int32_t ty = out.y[1];
        out.x[1] = out.x[2];
        out.y[1] = out.y[2];
        out.x[2] = tx;
        out.y[2] = ty;
        ord[1]   = 2;
        ord[2]   = 1;
        area2    = -area2;
    }

    for (int i = 0; i < 3; ++i) {
        out.z[i]         = in.pos[ord[i]].z;
        out.intensity[i] = in.intensity[ord[i]];
    }

    // w0 é a função de aresta da aresta (v1 -> v2), oposta ao vértice 0, e assim
    // por diante. Os incrementos saem da derivada de orient2d.
    for (int i = 0; i < 3; ++i) {
        const int a = (i + 1) % 3;
        const int b = (i + 2) % 3;
        out.step_x[i] = -(out.y[b] - out.y[a]) * kSubOne;
        out.step_y[i] = (out.x[b] - out.x[a]) * kSubOne;
        out.bias[i]   = is_top_left(out.x[a], out.y[a], out.x[b], out.y[b]) ? 0 : -1;
    }

    // A banda de guarda (clip.hpp) garante que area2 cabe em int32 com folga.
    out.area2 = static_cast<std::int32_t>(area2);
    return true;
}

// Recíproco da área, uma divisão por triângulo. Separado do setup porque só o
// z-buffer e o Gouraud interpolam: o algoritmo do pintor com sombreamento plano
// não lê baricêntrica nenhuma, e não deve pagar uma divisão por triângulo por
// algo que não usa.
template <class S>
inline void prepare_barycentric(RasterTri<S>& t) noexcept {
    t.inv_area2 = ScalarTraits<S>::area_recip(t.area2);
}

// Valores das três funções de aresta no centro do pixel (x, y), já com o viés
// da regra top-left aplicado. Dentro do triângulo <=> os três >= 0.
template <class S>
inline void edge_values_at(const RasterTri<S>& t, int x, int y, std::int32_t w[3]) noexcept {
    const std::int32_t px = pixel_center(x);
    const std::int32_t py = pixel_center(y);
    for (int i = 0; i < 3; ++i) {
        const int a = (i + 1) % 3;
        const int b = (i + 2) % 3;
        w[i] = static_cast<std::int32_t>(
                   orient2d(t.x[a], t.y[a], t.x[b], t.y[b], px, py)) +
               t.bias[i];
    }
}

// Caixa envolvente em pixels, já intersectada com a banda corrente.
// Devolve false quando não sobra nada para varrer.
template <class S>
inline bool raster_bounds(const RasterTri<S>& t, const Framebuffer& fb, int& x0, int& y0,
                          int& x1, int& y1) noexcept {
    std::int32_t minx = t.x[0], maxx = t.x[0], miny = t.y[0], maxy = t.y[0];
    for (int i = 1; i < 3; ++i) {
        if (t.x[i] < minx) minx = t.x[i];
        if (t.x[i] > maxx) maxx = t.x[i];
        if (t.y[i] < miny) miny = t.y[i];
        if (t.y[i] > maxy) maxy = t.y[i];
    }

    // Do subpixel para o índice de pixel cujo CENTRO pode estar coberto.
    // Divisão com arredondamento para baixo, correta também para negativos.
    auto floor_div = [](std::int32_t a, std::int32_t b) {
        return (a >= 0) ? a / b : -(((-a) + b - 1) / b);
    };
    x0 = floor_div(minx - kSubHalf + kSubOne - 1, kSubOne);
    x1 = floor_div(maxx - kSubHalf, kSubOne);
    y0 = floor_div(miny - kSubHalf + kSubOne - 1, kSubOne);
    y1 = floor_div(maxy - kSubHalf, kSubOne);

    // Scissor: laterais contra a tela, verticais contra a BANDA. É o que
    // substitui o recorte geométrico nos quatro planos laterais.
    if (x0 < 0) x0 = 0;
    if (y0 < fb.y0) y0 = fb.y0;
    if (x1 > fb.w - 1) x1 = fb.w - 1;
    if (y1 > fb.y_end() - 1) y1 = fb.y_end() - 1;

    return x0 <= x1 && y0 <= y1;
}

}  // namespace e3d

// e3d/raster/scanline.hpp — travessia por scanline.
//
// Documento, §2.2: o triângulo tratado como uma pilha de segmentos horizontais.
// Para cada linha determina-se o intervalo coberto e preenchem-se os pixels
// entre as duas bordas, sem avaliar nada fora do triângulo — o oposto da
// travessia por caixa envolvente da função de aresta.
//
// DUAS ADAPTAÇÕES EM RELAÇÃO À FORMULAÇÃO CLÁSSICA, e a razão de cada uma.
//
// 1. O intervalo de cada linha é obtido resolvendo as MESMAS funções de aresta
//    usadas pela outra variante, em vez de interpolar x ao longo das arestas.
//    Motivo: o fator sob teste é a TRAVESSIA. Se as duas variantes discordassem
//    sobre quais pixels pertencem ao triângulo, a diferença de tempo medida
//    incluiria uma diferença de trabalho, e o experimento deixaria de comparar
//    apenas o que declara comparar (R6). Resolvendo as mesmas desigualdades, as
//    duas produzem imagem idêntica por construção, e o que resta de diferença é
//    exatamente a estratégia de varredura.
//
// 2. O intervalo é calculado a partir da linha ABSOLUTA, não incrementado a
//    partir do topo do triângulo. Motivo: invariância de banda. Incrementar
//    x_esq e x_dir a partir da primeira linha da banda faria a imagem depender
//    do fatiamento — foi exatamente esse o bug encontrado no rasterizador de
//    linhas na F2. O custo é três avaliações da função de aresta por LINHA, não
//    por pixel.
//
// O que sobra de vantagem, e é o que o experimento vai medir: o laço interno só
// percorre pixels que estão dentro do triângulo.
#pragma once

#include "e3d/core/framebuffer.hpp"
#include "e3d/raster/tri.hpp"

namespace e3d {

namespace detail {

// Divisões inteiras com arredondamento definido também para operandos
// negativos. A divisão de C++ trunca em direção a zero, o que daria o intervalo
// errado do lado esquerdo da tela.
//
// EM 32 BITS, de propósito. São até três por linha de cada triângulo, e no
// Xtensa a divisão de 64 bits é rotina de software, enquanto a de 32 bits é
// instrução do processador. Os operandos cabem: os valores de aresta não passam
// de ~3e8 e os incrementos, de ~2e5 (orçamento de bits em clip.hpp), de modo
// que a + b - 1 também não estoura.
constexpr std::int32_t div_floor(std::int32_t a, std::int32_t b) noexcept {
    if (b < 0) {
        a = -a;
        b = -b;
    }
    return (a >= 0) ? a / b : -((-a + b - 1) / b);
}

constexpr std::int32_t div_ceil(std::int32_t a, std::int32_t b) noexcept {
    if (b < 0) {
        a = -a;
        b = -b;
    }
    return (a >= 0) ? (a + b - 1) / b : -((-a) / b);
}

}  // namespace detail

struct ScanlineRaster {
    static constexpr const char* name() noexcept { return "scanline"; }

    template <class S, class Sink>
    static void rasterize(const RasterTri<S>& t, Framebuffer& fb, Sink& sink) noexcept {
        int x0, y0, x1, y1;
        if (!raster_bounds(t, fb, x0, y0, x1, y1)) return;

        for (int y = y0; y <= y1; ++y) {
            // Valores das arestas no primeiro pixel da linha, calculados da
            // posição absoluta (adaptação 2).
            std::int32_t w[3];
            edge_values_at(t, x0, y, w);

            // Cada aresta impõe w_i(x) = w_i(x0) + (x - x0) * step_x_i >= 0.
            // Resolvendo em x, cada uma dá um limite inferior ou superior.
            int  xa    = x0;
            int  xb    = x1;
            bool vazio = false;

            for (int i = 0; i < 3; ++i) {
                const std::int32_t a = t.step_x[i];
                if (a == 0) {
                    // Aresta horizontal: a condição não depende de x.
                    if (w[i] < 0) {
                        vazio = true;
                        break;
                    }
                    continue;
                }
                // x >= x0 - w/a  (a > 0)   ou   x <= x0 - w/a  (a < 0)
                if (a > 0) {
                    const std::int32_t lim = x0 + detail::div_ceil(-w[i], a);
                    if (lim > xa) xa = lim;
                } else {
                    const std::int32_t lim = x0 + detail::div_floor(-w[i], a);
                    if (lim < xb) xb = lim;
                }
            }
            if (vazio || xa > xb) continue;

            // Avança os valores de aresta até o início do intervalo e preenche.
            for (int i = 0; i < 3; ++i) w[i] += t.step_x[i] * (xa - x0);

            for (int x = xa; x <= xb; ++x) {
                sink.emit(x, y, w);
                w[0] += t.step_x[0];
                w[1] += t.step_x[1];
                w[2] += t.step_x[2];
            }
        }
    }
};

}  // namespace e3d

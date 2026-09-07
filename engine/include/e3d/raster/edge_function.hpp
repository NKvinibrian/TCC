// e3d/raster/edge_function.hpp — travessia por função de aresta (Pineda, 1988).
//
// Documento, §2.2.1. Varre a caixa envolvente do triângulo avaliando as três
// funções de aresta em cada centro de pixel; o pixel pertence ao triângulo
// quando as três têm o mesmo sinal.
//
// A propriedade que torna o método atrativo para o alvo é o cálculo incremental:
// avançar um pixel em x soma uma constante a cada função, avançar em y soma
// outra. O laço interno é adição inteira e comparação — sem divisão, sem
// multiplicação, sem ponto flutuante (documento, §2.2.1).
//
// Custo da simplicidade: pixels da caixa que caem fora do triângulo são
// avaliados e descartados. Para um triângulo retângulo isósceles inscrito na
// caixa isso é cerca de metade; em triângulos finos e oblíquos pode passar de
// 80% (documento, §2.2.1). Travessias mais espertas reduzem esse desperdício ao
// custo de controle de fluxo mais complexo — é justamente o compromisso que o
// experimento vai medir contra o scanline.
//
// INVARIÂNCIA DE BANDA — de graça, aqui. Os valores da linha inicial são
// calculados a partir da posição ABSOLUTA do primeiro pixel da banda, nunca
// arrastados de uma linha anterior. Cada pixel é uma função pura da sua
// coordenada e do triângulo, então fatiar a tela não pode alterar o resultado.
// (No scanline isso exige cuidado explícito; ver scanline.hpp.)
#pragma once

#include "e3d/core/framebuffer.hpp"
#include "e3d/raster/tri.hpp"

namespace e3d {

struct EdgeFunctionRaster {
    static constexpr const char* name() noexcept { return "edge"; }

    // `sink.emit(x, y, w)` recebe os três valores de aresta já calculados, que o
    // laço tem em registrador de qualquer forma. Passá-los custa nada e permite
    // ao sink interpolar profundidade e atributos; um sink que não use nada
    // disso — paint order com cor plana — não paga por eles, porque o
    // compilador elimina o cálculo morto depois do inlining.
    template <class S, class Sink>
    static void rasterize(const RasterTri<S>& t, Framebuffer& fb, Sink& sink) noexcept {
        int x0, y0, x1, y1;
        if (!raster_bounds(t, fb, x0, y0, x1, y1)) return;

        std::int32_t row[3];
        edge_values_at(t, x0, y0, row);

        for (int y = y0; y <= y1; ++y) {
            std::int32_t w[3] = {row[0], row[1], row[2]};

            for (int x = x0; x <= x1; ++x) {
                // Dentro <=> as três funções não-negativas. O viés top-left já
                // está embutido nos valores.
                if ((w[0] | w[1] | w[2]) >= 0) sink.emit(x, y, w);

                w[0] += t.step_x[0];
                w[1] += t.step_x[1];
                w[2] += t.step_x[2];
            }

            row[0] += t.step_y[0];
            row[1] += t.step_y[1];
            row[2] += t.step_y[2];
        }
    }
};

}  // namespace e3d

// e3d/core/framebuffer.hpp — a superfície de desenho da engine.
//
// FRONTEIRA DE PORTABILIDADE (ver PLANO.md §2)
// Este struct é o mais fundo que a engine vai: ela escreve aqui e nada mais.
// Não há herança nem função virtual — `plot` compila para um único store.
// A 320x240 e 30 fps são 2,3 M pixels/s, e o ESP32 a 240 MHz dá 104 ciclos por
// pixel para o pipeline inteiro; uma chamada indireta por pixel consumiria o
// orçamento do quadro sozinha. Quem é virtual é hal::IDisplay, chamado uma vez
// por banda.
//
// BANDAS
// O framebuffer representa uma faixa horizontal [y0, y0+h) da tela, não
// necessariamente a tela toda. Todo o resto da engine trabalha em coordenadas
// ABSOLUTAS de tela; a subtração de y0 acontece só aqui. Com y0 = 0 e
// h = altura da tela recai no caso de quadro inteiro, que é o que o backend SDL
// usa. Mesmo código, os dois modos.
#pragma once

#include <cstddef>
#include <cstdint>

#include "e3d/core/assert.hpp"
#include "e3d/core/color.hpp"

namespace e3d {

struct Framebuffer {
    Color*        px = nullptr;  // não é dono da memória
    std::int16_t  w  = 0;        // largura (sempre a largura da tela)
    std::int16_t  h  = 0;        // altura DESTA banda
    std::int16_t  y0 = 0;        // primeira linha da banda, em coordenadas de tela

    // Meia-aberto: [y0, y_end).
    constexpr std::int16_t y_end() const noexcept {
        return static_cast<std::int16_t>(y0 + h);
    }

    constexpr bool contains_row(int y) const noexcept {
        return y >= y0 && y < y0 + h;
    }

    // Coordenadas ABSOLUTAS de tela. Sem verificação de limites em release:
    // este é o laço interno do rasterizador.
    inline void plot(int x, int y, Color c) noexcept {
        E3D_ASSERT(x >= 0 && x < w);
        E3D_ASSERT(y >= y0 && y < y0 + h);
        px[static_cast<std::size_t>(y - y0) * static_cast<std::size_t>(w) +
           static_cast<std::size_t>(x)] = c;
    }

    inline Color at(int x, int y) const noexcept {
        E3D_ASSERT(x >= 0 && x < w);
        E3D_ASSERT(y >= y0 && y < y0 + h);
        return px[static_cast<std::size_t>(y - y0) * static_cast<std::size_t>(w) +
                  static_cast<std::size_t>(x)];
    }

    // Ponteiro para o início da linha y (absoluta). O preenchimento de span do
    // rasterizador vai escrever por aqui, evitando recalcular o offset por pixel.
    inline Color* row(int y) noexcept {
        E3D_ASSERT(y >= y0 && y < y0 + h);
        return px + static_cast<std::size_t>(y - y0) * static_cast<std::size_t>(w);
    }

    inline const Color* row(int y) const noexcept {
        E3D_ASSERT(y >= y0 && y < y0 + h);
        return px + static_cast<std::size_t>(y - y0) * static_cast<std::size_t>(w);
    }

    void clear(Color c) noexcept {
        const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
        for (std::size_t i = 0; i < n; ++i) px[i] = c;
    }

    std::size_t pixel_count() const noexcept {
        return static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    }

    std::size_t size_bytes() const noexcept { return pixel_count() * sizeof(Color); }
};

}  // namespace e3d

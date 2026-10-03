// e3d/core/band_renderer.hpp — o laço de quadro.
//
// Renderiza a tela em faixas horizontais e entrega cada uma ao display. É a
// mitigação estrutural dos dois riscos altos do PLANO.md:
//
//   Risco 1 (banda do SPI)  ao entregar por faixa, o DMA da faixa n pode correr
//                           enquanto a faixa n+1 é rasterizada. Sobrepor
//                           transferência e cômputo é o que salva o quadro.
//   Risco 2 (SRAM)          framebuffer e z-buffer passam a custar w*band_h em
//                           vez de w*h. A 320x16: 10 KB cada, contra 150 KB —
//                           e 150 KB não existem no alvo (o segmento estático
//                           inteiro tem 124.580 B).
//
// Com band_height == altura da tela recai em quadro inteiro, e é assim que o
// backend SDL roda. O mesmo código serve aos dois casos: nenhuma variante do
// laço de quadro entre host e alvo.
//
// A memória é do chamador. O núcleo não aloca (R4).
#pragma once

#include <cstdint>
#include <utility>

#include "e3d/core/assert.hpp"
#include "e3d/core/color.hpp"
#include "e3d/core/framebuffer.hpp"
#include "e3d/hal/clock.hpp"
#include "e3d/hal/display.hpp"

namespace e3d {

// Buffers da banda.
//
// COM DOIS BUFFERS a engine sobrepõe transferência e cômputo: enquanto a banda n
// viaja pelo barramento, a banda n+1 é rasterizada no outro buffer. É a
// mitigação do risco 1 do PLANO.md, e no ESP32 ela vale quase o dobro de quadros
// por segundo — as duas parcelas medidas no alvo são 15,8 ms de desenho contra
// 18,0 ms de transferência, ou seja quase perfeitamente balanceadas.
//
// COM UM BUFFER só, o comportamento é o sequencial de sempre. É o que o backend
// SDL usa, e é o caminho de comparação: sem medir o sequencial não há como
// afirmar quanto a sobreposição ganhou.
//
// A conversão implícita a partir de um Color* mantém as chamadas de buffer único
// escrevendo-se exatamente como antes.
struct BandBuffers {
    Color* a = nullptr;
    Color* b = nullptr;  // nulo = sem sobreposição

    constexpr BandBuffers(Color* unico) noexcept : a(unico) {}
    constexpr BandBuffers(Color* primeiro, Color* segundo) noexcept
        : a(primeiro), b(segundo) {}

    constexpr bool doubled() const noexcept { return b != nullptr; }
    constexpr Color* operator[](int banda) const noexcept {
        return (b != nullptr && (banda & 1)) ? b : a;
    }
};

// Bytes que o chamador precisa reservar para `band_storage`.
constexpr std::size_t band_storage_bytes(int width, int band_height) noexcept {
    return static_cast<std::size_t>(width) * static_cast<std::size_t>(band_height) *
           sizeof(Color);
}

// Número de faixas necessárias para cobrir `height` (a última pode ser menor).
constexpr int band_count(int height, int band_height) noexcept {
    return (height + band_height - 1) / band_height;
}

// As duas parcelas do orçamento de 33 ms, medidas separadamente.
//
// Não é detalhe de instrumentação: no ESP32 a transferência de 320x240x16 bits
// custa 15,4 ms a 80 MHz de SPI e 30,7 ms a 40 MHz. Se as duas parcelas fossem
// somadas num número só, "todas as configurações dão ~31 fps" seria
// indistinguível de "todas são limitadas pelo barramento" — e a segunda leitura
// é a verdadeira. Separá-las aqui é o que torna o experimento capaz de
// distinguir as duas hipóteses.
struct FrameStats {
    std::uint64_t draw_us    = 0;  // dentro do callback de desenho
    std::uint64_t present_us = 0;  // dentro de present() + end_frame()
    int           bands      = 0;

    std::uint64_t total_us() const noexcept { return draw_us + present_us; }
};

namespace detail {

// Implementação única das duas variantes. `clock` e `stats` nulos eliminam a
// medição inteira: no caso não-instrumentado eles são constantes conhecidas em
// tempo de compilação depois do inlining, e os ramos desaparecem.
template <class DrawFn>
void render_banded_impl(hal::IDisplay& display, BandBuffers bufs, std::int16_t band_height,
                        DrawFn&& draw, const hal::IClock* clock, FrameStats* stats) {
    const hal::DisplayInfo info = display.info();
    E3D_ASSERT(bufs.a != nullptr);
    E3D_ASSERT(band_height > 0 && band_height <= info.h);

    if (stats) *stats = FrameStats{};

    display.begin_frame();

    int indice = 0;
    for (std::int16_t y0 = 0; y0 < info.h;
         y0 = static_cast<std::int16_t>(y0 + band_height), ++indice) {
        // A última faixa é truncada quando a altura não é múltipla de band_height.
        const std::int16_t h =
            static_cast<std::int16_t>((y0 + band_height <= info.h) ? band_height : info.h - y0);

        // Com dois buffers, bandas consecutivas alternam. O `present` de um
        // backend com DMA retorna antes de a transferência terminar, então
        // reutilizar o mesmo buffer na banda seguinte corromperia o que está no
        // barramento — é essa alternância que torna a sobreposição segura.
        Color* const destino = bufs[indice];
        Framebuffer  fb{destino, info.w, h, y0};

        if (clock && stats) {
            const std::uint64_t t0 = clock->micros();
            draw(fb);
            const std::uint64_t t1 = clock->micros();
            display.present(destino, y0, h);
            const std::uint64_t t2 = clock->micros();
            stats->draw_us += t1 - t0;
            stats->present_us += t2 - t1;
            ++stats->bands;
        } else {
            draw(fb);
            display.present(destino, y0, h);
        }
    }

    if (clock && stats) {
        // end_frame é onde o backend espera o DMA pendente (ESP32) ou bloqueia
        // no vsync (SDL). Sem contabilizá-lo aqui, o custo real de colocar o
        // quadro na tela ficaria invisível.
        const std::uint64_t t0 = clock->micros();
        display.end_frame();
        stats->present_us += clock->micros() - t0;
    } else {
        display.end_frame();
    }
}

}  // namespace detail

// `draw` é chamado uma vez por faixa, com um Framebuffer cujo y0 já aponta para
// a linha certa da tela. Quem desenha trabalha sempre em coordenadas absolutas.
template <class DrawFn>
void render_banded(hal::IDisplay& display, BandBuffers bufs, std::int16_t band_height,
                   DrawFn&& draw) {
    detail::render_banded_impl(display, bufs, band_height, std::forward<DrawFn>(draw), nullptr,
                               nullptr);
}

// Mesma coisa, medindo desenho e apresentação separadamente.
template <class DrawFn>
void render_banded(hal::IDisplay& display, BandBuffers bufs, std::int16_t band_height,
                   DrawFn&& draw, const hal::IClock& clock, FrameStats& stats) {
    detail::render_banded_impl(display, bufs, band_height, std::forward<DrawFn>(draw), &clock,
                               &stats);
}

}  // namespace e3d

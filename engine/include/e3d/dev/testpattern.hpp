// e3d/dev/testpattern.hpp — cena sintética para a F0, antes de existir 3D.
//
// NÃO faz parte da engine: é utilitário de desenvolvimento, usado pelo viewer e
// pelos testes golden. Fica aqui, e não duplicado nos dois, porque o valor do
// teste golden vem justamente de exercitar o mesmo código que o viewer mostra.
//
// Tudo é escrito em função de coordenadas ABSOLUTAS de tela. É o que torna o
// resultado independente do fatiamento em bandas — propriedade verificada por
// tests/golden/test_banding.cpp, que renderiza a 240 e a 40 linhas por banda e
// exige imagens idênticas.
#pragma once

#include <cstdint>

#include "e3d/core/color.hpp"
#include "e3d/core/framebuffer.hpp"

namespace e3d::dev {

// Retângulo em coordenadas de tela, recortado contra a banda corrente.
inline void fill_rect(Framebuffer& fb, int x0, int y0, int x1, int y1, Color c) noexcept {
    if (x0 < 0) x0 = 0;
    if (y0 < fb.y0) y0 = fb.y0;
    if (x1 > fb.w) x1 = fb.w;
    if (y1 > fb.y_end()) y1 = fb.y_end();
    for (int y = y0; y < y1; ++y) {
        Color* r = fb.row(y);
        for (int x = x0; x < x1; ++x) r[x] = c;
    }
}

// Padrão determinístico dado (largura, altura, quadro). Sem ponto flutuante:
// aritmética inteira aqui garante que host e ESP32 produzam bit a bit a mesma
// imagem, o que é pré-requisito para comparar contra um golden gerado no host.
inline void draw_test_pattern(Framebuffer& fb, int screen_w, int screen_h, int frame) noexcept {
    const int y_lo = fb.y0;
    const int y_hi = fb.y_end();

    // Fundo: gradiente diagonal, deslocado no tempo.
    for (int y = y_lo; y < y_hi; ++y) {
        Color* row = fb.row(y);
        const int gy = (y * 255) / (screen_h > 1 ? screen_h - 1 : 1);
        for (int x = 0; x < fb.w; ++x) {
            const int gx = (x * 255) / (screen_w > 1 ? screen_w - 1 : 1);
            row[x] = rgb(static_cast<std::uint8_t>(gx),
                         static_cast<std::uint8_t>(gy),
                         static_cast<std::uint8_t>((gx + gy + frame * 4) & 0xFF));
        }
    }

    // Faixas de referência: pretos e brancos saturados verificam que a
    // conversão 565 -> 888 replica bits (0x1F precisa virar 0xFF, não 0xF8).
    const int bar_h = screen_h / 12;
    fill_rect(fb, 0, 0, screen_w, bar_h, color::kBlack);
    fill_rect(fb, 0, screen_h - bar_h, screen_w, screen_h, color::kWhite);

    // Três quadrados primários, deslizando na horizontal. O deslocamento inicial
    // de meia tela coloca os três dentro do quadro 0, que é o quadro congelado
    // como referência golden — senão o vermelho começaria fora e o teste de
    // regressão nunca o veria.
    const int s = screen_h / 5;
    const int t = (frame * 2 + screen_w / 2) % (screen_w + s);
    fill_rect(fb, t - s, screen_h / 2 - s / 2, t, screen_h / 2 + s / 2, color::kRed);
    fill_rect(fb, t - s + s / 3, screen_h / 3 - s / 2, t + s / 3, screen_h / 3 + s / 2,
              color::kGreen);
    fill_rect(fb, t - s + 2 * s / 3, 2 * screen_h / 3 - s / 2, t + 2 * s / 3,
              2 * screen_h / 3 + s / 2, color::kBlue);

    // Diagonal ponto a ponto: exercita plot(), não só o preenchimento de span.
    for (int x = 0; x < screen_w; ++x) {
        const int y = (x * screen_h) / screen_w;
        if (y >= y_lo && y < y_hi) fb.plot(x, y, color::kWhite);
    }
}

}  // namespace e3d::dev

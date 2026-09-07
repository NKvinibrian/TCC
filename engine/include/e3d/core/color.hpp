// e3d/core/color.hpp — RGB565, o formato nativo do painel ILI9341.
//
// Escolhido como formato do framebuffer para que o caminho até o display não
// tenha nenhuma conversão: o que a engine escreve é o que o DMA envia pelo SPI.
// O backend SDL usa SDL_PIXELFORMAT_RGB565 pelo mesmo motivo — host e alvo
// exercitam exatamente o mesmo código.
#pragma once

#include <cstdint>

namespace e3d {

using Color = std::uint16_t;

// Empacota 8 bits por canal em 5-6-5.
constexpr Color rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b) noexcept {
    return static_cast<Color>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// Desempacota com replicação de bits: os bits altos de cada canal preenchem os
// baixos, de modo que 0x1F (5 bits) vira 0xFF e não 0xF8. Sem isso o branco
// não seria branco. Usada na conversão para PPM nos testes golden.
constexpr void to_rgb888(Color c, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b) noexcept {
    const std::uint8_t r5 = static_cast<std::uint8_t>((c >> 11) & 0x1F);
    const std::uint8_t g6 = static_cast<std::uint8_t>((c >> 5) & 0x3F);
    const std::uint8_t b5 = static_cast<std::uint8_t>(c & 0x1F);
    r = static_cast<std::uint8_t>((r5 << 3) | (r5 >> 2));
    g = static_cast<std::uint8_t>((g6 << 2) | (g6 >> 4));
    b = static_cast<std::uint8_t>((b5 << 3) | (b5 >> 2));
}

// Multiplica uma cor por uma intensidade, em 0..256 (256 = 1,0).
//
// Opera DIRETO em 565, sem desempacotar para 888 e reempacotar: são três
// multiplicações e três deslocamentos, contra o dobro disso pelo caminho longo.
// É a operação por pixel do sombreamento de Gouraud, então o custo aqui aparece
// na medição.
//
// A saturação por canal é o que permite ao modelo de iluminação devolver valores
// acima de 1: um realce especular satura o canal em vez de estourar.
constexpr Color modulate(Color c, int q) noexcept {
    if (q < 0) q = 0;
    int r = static_cast<int>((c >> 11) & 0x1F) * q >> 8;
    int g = static_cast<int>((c >> 5) & 0x3F) * q >> 8;
    int b = static_cast<int>(c & 0x1F) * q >> 8;
    if (r > 31) r = 31;
    if (g > 63) g = 63;
    if (b > 31) b = 31;
    return static_cast<Color>((r << 11) | (g << 5) | b);
}

namespace color {
inline constexpr Color kBlack = rgb(0, 0, 0);
inline constexpr Color kWhite = rgb(255, 255, 255);
inline constexpr Color kRed   = rgb(255, 0, 0);
inline constexpr Color kGreen = rgb(0, 255, 0);
inline constexpr Color kBlue  = rgb(0, 0, 255);
}  // namespace color

}  // namespace e3d

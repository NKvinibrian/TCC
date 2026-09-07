// e3d/visibility/z_buffer.hpp — determinação de visibilidade por profundidade.
//
// Documento, §2.2.2 e §4.2. Cada pixel guarda a profundidade do fragmento
// desenhado; um novo fragmento só sobrescreve se estiver mais próximo. Resolve
// corretamente os casos em que o algoritmo do pintor falha — interpenetração e
// ciclos de oclusão — ao custo de memória e de trabalho por pixel.
//
// A memória é o ponto do experimento: 2 bytes por pixel são 150 KB a 320x240
// (documento, §4.2), e é essa cifra que o algoritmo do pintor economiza. Com
// renderização em bandas o custo cai para 25 KB por banda de 40 linhas, que é o
// que torna esta variante viável na SRAM do ESP32 (PLANO.md, risco 2).
//
// O buffer é da BANDA, não da tela: os índices são relativos a y0, exatamente
// como no Framebuffer.
#pragma once

#include <cstddef>
#include <cstdint>

#include "e3d/core/assert.hpp"
#include "e3d/core/depth.hpp"

namespace e3d {

struct ZBuffer {
    static constexpr const char* name() noexcept { return "zbuffer"; }

    // Não precisa de ordenação: a comparação por pixel resolve a visibilidade
    // em qualquer ordem de submissão. É a economia que compensa o custo por
    // pixel e a memória.
    static constexpr bool kNeedsSort = false;
    static constexpr bool kDepthTest = true;

    struct Buffer {
        Depth* buf = nullptr;
        int    w   = 0;
        int    h   = 0;
        int    y0  = 0;

        // A memória é do chamador (R4): w * h posições.
        void attach(Depth* storage, int width, int height, int band_y0) noexcept {
            buf = storage;
            w   = width;
            h   = height;
            y0  = band_y0;
        }

        void clear() noexcept {
            const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
            for (std::size_t i = 0; i < n; ++i) buf[i] = kDepthFar;
        }

        static constexpr std::size_t bytes_per_pixel() noexcept { return sizeof(Depth); }

        // Menor = mais perto. Escreve e aceita o fragmento apenas se ele estiver
        // à frente do que já está guardado.
        //
        // O teste é estritamente `<`, não `<=`: com `<=`, dois triângulos
        // coplanares alternariam qual vence conforme a ordem de submissão, e a
        // imagem passaria a depender da ordem dos índices na malha — variação
        // que o experimento não controla.
        inline bool test_and_write(int x, int y, Depth z) noexcept {
            E3D_ASSERT(x >= 0 && x < w);
            E3D_ASSERT(y >= y0 && y < y0 + h);
            Depth& slot = buf[static_cast<std::size_t>(y - y0) * static_cast<std::size_t>(w) +
                              static_cast<std::size_t>(x)];
            if (z < slot) {
                slot = z;
                return true;
            }
            return false;
        }
    };
};

}  // namespace e3d

// tests/support/image.hpp — comparação de imagens para os testes golden.
//
// A comparação é em RGB565, o formato nativo do framebuffer, e não em RGB888.
// O ida-e-volta 565 -> 888 -> 565 do PPM é exato (a replicação de bits de
// to_rgb888 é revertida pelo mascaramento de rgb()), então gravar em PPM não
// introduz tolerância nenhuma: a igualdade esperada é bit a bit.
//
// Em PG II este mesmo comparador produz a métrica de qualidade visual —
// percentual de pixels divergentes entre uma variante e a configuração de
// referência. Por isso ele reporta contagem e pior caso, não só um booleano.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "e3d/core/color.hpp"
#include "headless/ppm.hpp"

namespace e3d::test {

struct ImageDiff {
    std::size_t differing   = 0;  // pixels diferentes
    std::size_t total       = 0;
    int         worst_delta = 0;  // maior diferença por canal, em 0..255
    int         first_x     = -1;
    int         first_y     = -1;

    bool   identical() const { return differing == 0; }
    double percent() const {
        return total ? (100.0 * static_cast<double>(differing) / static_cast<double>(total)) : 0.0;
    }
};

inline ImageDiff compare(const Color* a, const Color* b, int w, int h) {
    ImageDiff d;
    d.total = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                                  static_cast<std::size_t>(x);
            if (a[i] == b[i]) continue;
            if (d.differing == 0) {
                d.first_x = x;
                d.first_y = y;
            }
            ++d.differing;

            std::uint8_t ar, ag, ab, br, bg, bb;
            to_rgb888(a[i], ar, ag, ab);
            to_rgb888(b[i], br, bg, bb);
            const int dr = std::abs(static_cast<int>(ar) - static_cast<int>(br));
            const int dg = std::abs(static_cast<int>(ag) - static_cast<int>(bg));
            const int db = std::abs(static_cast<int>(ab) - static_cast<int>(bb));
            const int worst = dr > dg ? (dr > db ? dr : db) : (dg > db ? dg : db);
            if (worst > d.worst_delta) d.worst_delta = worst;
        }
    }
    return d;
}

// Diretório de dados golden, injetado pelo CMake para que a suíte rode a partir
// de qualquer diretório de trabalho.
inline std::string golden_path(const char* name) {
    return std::string(E3D_GOLDEN_DIR) + "/" + name;
}

// Grava o que foi produzido ao lado do esperado quando um teste falha. Sem isto
// a única informação de uma falha seria "N pixels diferentes"; com isto dá para
// abrir as duas imagens e ver o que aconteceu.
inline void dump_failure(const char* name, const Color* px, int w, int h) {
    const std::string out = std::string(E3D_ARTIFACT_DIR) + "/" + name;
    e3d::headless::save_ppm(out.c_str(), px, w, h);
}

}  // namespace e3d::test

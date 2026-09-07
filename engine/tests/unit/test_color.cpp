#include <doctest.h>

#include "e3d/core/color.hpp"

using namespace e3d;

TEST_CASE("rgb565 empacota nos bits certos") {
    CHECK(rgb(0, 0, 0) == 0x0000);
    CHECK(rgb(255, 255, 255) == 0xFFFF);
    CHECK(rgb(255, 0, 0) == 0xF800);
    CHECK(rgb(0, 255, 0) == 0x07E0);
    CHECK(rgb(0, 0, 255) == 0x001F);
}

TEST_CASE("branco saturado volta como branco saturado") {
    // A armadilha clássica: expandir 5 bits com um shift à esquerda dá 0xF8, e o
    // branco vira cinza. A replicação de bits de to_rgb888 é o que corrige isso.
    std::uint8_t r, g, b;
    to_rgb888(rgb(255, 255, 255), r, g, b);
    CHECK(r == 255);
    CHECK(g == 255);
    CHECK(b == 255);

    to_rgb888(rgb(0, 0, 0), r, g, b);
    CHECK(r == 0);
    CHECK(g == 0);
    CHECK(b == 0);
}

TEST_CASE("565 -> 888 -> 565 é exato para toda cor representável") {
    // Esta é a propriedade da qual os testes golden dependem: gravar em PPM e
    // reler não pode alterar um único pixel, senão a comparação precisaria de
    // tolerância e deixaria de detectar regressões pequenas.
    for (std::uint32_t c = 0; c <= 0xFFFF; ++c) {
        const Color original = static_cast<Color>(c);
        std::uint8_t r, g, b;
        to_rgb888(original, r, g, b);
        REQUIRE(rgb(r, g, b) == original);
    }
}

TEST_CASE("constantes de cor conferem") {
    CHECK(color::kBlack == rgb(0, 0, 0));
    CHECK(color::kWhite == rgb(255, 255, 255));
    CHECK(color::kRed == rgb(255, 0, 0));
}

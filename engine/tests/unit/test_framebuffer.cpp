#include <doctest.h>

#include <vector>

#include "e3d/core/framebuffer.hpp"

using namespace e3d;

TEST_CASE("plot e at usam coordenadas absolutas de tela") {
    std::vector<Color> px(16 * 4, 0);
    Framebuffer fb{px.data(), 16, 4, 0};

    fb.plot(3, 2, color::kRed);
    CHECK(fb.at(3, 2) == color::kRed);
    CHECK(px[2 * 16 + 3] == color::kRed);
}

TEST_CASE("uma banda deslocada mapeia y absoluto para a linha certa do buffer") {
    // O ponto central do projeto de bandas: quem desenha trabalha sempre em
    // coordenadas de tela e nunca sabe que está numa faixa. A subtração de y0
    // acontece só dentro do Framebuffer.
    std::vector<Color> px(16 * 4, 0);
    Framebuffer fb{px.data(), 16, 4, 120};  // banda cobrindo as linhas 120..123

    CHECK(fb.y_end() == 124);
    CHECK(fb.contains_row(120));
    CHECK(fb.contains_row(123));
    CHECK_FALSE(fb.contains_row(119));
    CHECK_FALSE(fb.contains_row(124));

    fb.plot(5, 120, color::kGreen);  // primeira linha da banda
    fb.plot(6, 123, color::kBlue);   // última linha da banda

    CHECK(px[0 * 16 + 5] == color::kGreen);
    CHECK(px[3 * 16 + 6] == color::kBlue);
    CHECK(fb.at(5, 120) == color::kGreen);
}

TEST_CASE("row devolve o início da linha absoluta") {
    std::vector<Color> px(8 * 3, 0);
    Framebuffer fb{px.data(), 8, 3, 50};

    Color* r = fb.row(51);
    CHECK(r == px.data() + 8);
    r[2] = color::kWhite;
    CHECK(fb.at(2, 51) == color::kWhite);
}

TEST_CASE("clear preenche só a banda") {
    std::vector<Color> px(8 * 2, 0x1234);
    Framebuffer fb{px.data(), 8, 2, 30};
    fb.clear(color::kBlack);
    for (Color c : px) CHECK(c == color::kBlack);
}

TEST_CASE("contabilidade de tamanho") {
    Framebuffer fb{nullptr, 320, 40, 0};
    CHECK(fb.pixel_count() == 320u * 40u);
    // 25 KB por banda, contra os 150 KB de um framebuffer de quadro inteiro:
    // é o número que torna o z-buffer viável no ESP32 (PLANO.md, risco 2).
    CHECK(fb.size_bytes() == 25600u);

    Framebuffer full{nullptr, 320, 240, 0};
    CHECK(full.size_bytes() == 153600u);
}

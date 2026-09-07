#include <doctest.h>

#include <vector>

#include "e3d/core/framebuffer.hpp"
#include "e3d/raster/line.hpp"

using namespace e3d;

namespace {
int count_lit(const std::vector<Color>& px) {
    int n = 0;
    for (Color c : px)
        if (c != 0) ++n;
    return n;
}
}  // namespace

TEST_CASE("linha horizontal e vertical") {
    std::vector<Color> px(16 * 8, 0);
    Framebuffer        fb{px.data(), 16, 8, 0};

    draw_line(fb, 2, 3, 9, 3, color::kWhite, 8);
    CHECK(count_lit(px) == 8);  // inclusive nas duas pontas
    CHECK(fb.at(2, 3) == color::kWhite);
    CHECK(fb.at(9, 3) == color::kWhite);
    CHECK(fb.at(10, 3) == 0);
}

TEST_CASE("linha de um único pixel") {
    std::vector<Color> px(16 * 8, 0);
    Framebuffer        fb{px.data(), 16, 8, 0};
    draw_line(fb, 5, 5, 5, 5, color::kWhite, 8);
    CHECK(count_lit(px) == 1);
}

TEST_CASE("segmento inteiramente fora não desenha nada") {
    std::vector<Color> px(16 * 8, 0);
    Framebuffer        fb{px.data(), 16, 8, 0};
    draw_line(fb, -50, -50, -10, -10, color::kWhite, 8);
    draw_line(fb, 100, 100, 200, 200, color::kWhite, 8);
    CHECK(count_lit(px) == 0);
}

TEST_CASE("segmento que atravessa a tela é recortado, não descartado") {
    // Recortar em vez de testar pixel a pixel é o que mantém o custo
    // proporcional à parte visível: sem isso, um vértice logo após o plano near
    // geraria milhares de iterações fora da banda.
    std::vector<Color> px(16 * 8, 0);
    Framebuffer        fb{px.data(), 16, 8, 0};
    draw_line(fb, -1000, 4, 1000, 4, color::kWhite, 8);
    CHECK(count_lit(px) == 16);  // a linha 4 inteira
}

TEST_CASE("o recorte respeita a banda, não a tela") {
    // Banda cobrindo as linhas 100..119 de uma tela de 240.
    std::vector<Color> px(16 * 20, 0);
    Framebuffer        fb{px.data(), 16, 20, 100};

    // Linha vertical atravessando a tela toda: só o trecho da banda aparece.
    draw_line(fb, 8, 0, 8, 239, color::kWhite, 240);
    CHECK(count_lit(px) == 20);
    CHECK(fb.at(8, 100) == color::kWhite);
    CHECK(fb.at(8, 119) == color::kWhite);

    // Linha inteiramente fora da banda não escreve nada.
    std::fill(px.begin(), px.end(), Color{0});
    draw_line(fb, 0, 10, 15, 12, color::kWhite, 240);
    CHECK(count_lit(px) == 0);
}

TEST_CASE("a linha é simétrica nas duas direções") {
    std::vector<Color> a(32 * 32, 0), b(32 * 32, 0);
    Framebuffer        fa{a.data(), 32, 32, 0};
    Framebuffer        fb{b.data(), 32, 32, 0};

    draw_line(fa, 3, 5, 28, 27, color::kWhite, 32);
    draw_line(fb, 28, 27, 3, 5, color::kWhite, 32);
    // Bresenham pode escolher pixels diferentes conforme o sentido; o que
    // precisa valer é que as duas pontas e a contagem coincidam.
    CHECK(count_lit(a) == count_lit(b));
    CHECK(fa.at(3, 5) == color::kWhite);
    CHECK(fb.at(3, 5) == color::kWhite);
    CHECK(fa.at(28, 27) == color::kWhite);
    CHECK(fb.at(28, 27) == color::kWhite);
}

TEST_CASE("a linha é idêntica seja qual for a altura da banda") {
    // Este teste existe por causa de um bug real: recortando o segmento na
    // fronteira da banda, o ponto de entrada é arredondado para inteiro, o termo
    // de erro do Bresenham começa em outro valor e a linha escolhe pixels
    // diferentes conforme o fatiamento. O recorte precisa ser contra a tela.
    constexpr int kW = 40, kH = 24;

    auto render = [&](int band_h) {
        std::vector<Color> tela(static_cast<std::size_t>(kW * kH), 0);
        for (int y0 = 0; y0 < kH; y0 += band_h) {
            const int h = (y0 + band_h <= kH) ? band_h : kH - y0;
            Framebuffer fb{tela.data() + static_cast<std::size_t>(y0 * kW),
                           static_cast<std::int16_t>(kW), static_cast<std::int16_t>(h),
                           static_cast<std::int16_t>(y0)};
            // Um leque de linhas em inclinações variadas, incluindo as que
            // cruzam várias bandas.
            draw_line(fb, 1, 1, 38, 22, color::kWhite, kH);
            draw_line(fb, 38, 2, 2, 21, color::kRed, kH);
            draw_line(fb, 20, 0, 20, 23, color::kGreen, kH);
            draw_line(fb, 0, 12, 39, 13, color::kBlue, kH);
            draw_line(fb, -20, -8, 60, 30, color::kWhite, kH);
        }
        return tela;
    };

    const std::vector<Color> ref = render(kH);  // quadro inteiro
    for (int bh : {12, 8, 7, 5, 3, 1}) {
        const std::vector<Color> got = render(bh);
        CAPTURE(bh);
        REQUIRE(got == ref);
    }
}

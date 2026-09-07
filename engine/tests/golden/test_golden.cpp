// Testes golden da F0.
//
// Dois papéis distintos:
//
//   1. INVARIÂNCIA DE BANDA — renderizar em 240, 40, 32 ou 17 linhas por banda
//      precisa produzir a MESMA imagem, bit a bit. É a verificação da decisão
//      de projeto que mitiga os riscos 1 e 2 do PLANO.md. Sem este teste, um
//      erro de recorte na fronteira das bandas só apareceria no ESP32, onde
//      depurar custa muito mais caro.
//
//   2. REGRESSÃO CONTRA REFERÊNCIA — a imagem gravada em disco trava o
//      comportamento atual. É o mesmo mecanismo que em PG II vai comparar as 32
//      configurações entre si e produzir a métrica de qualidade visual.
#include <doctest.h>

#include <vector>

#include "e3d/core/band_renderer.hpp"
#include "e3d/dev/testpattern.hpp"
#include "headless/headless_display.hpp"
#include "headless/ppm.hpp"
#include "support/image.hpp"

using namespace e3d;

namespace {

constexpr std::int16_t kW = 320;
constexpr std::int16_t kH = 240;

// Renderiza o padrão de teste com a altura de banda pedida e devolve o quadro.
std::vector<Color> render(std::int16_t band_height, int frame) {
    headless::HeadlessDisplay disp(kW, kH);
    std::vector<Color> band(static_cast<std::size_t>(kW) *
                            static_cast<std::size_t>(band_height));
    render_banded(disp, band.data(), band_height, [&](Framebuffer& fb) {
        dev::draw_test_pattern(fb, kW, kH, frame);
    });
    return std::vector<Color>(disp.pixels(), disp.pixels() + disp.pixel_count());
}

}  // namespace

TEST_CASE("a imagem não depende do fatiamento em bandas") {
    const std::vector<Color> full = render(kH, 0);  // quadro inteiro: a referência

    // 40 divide 240; 32 e 17 não — a última banda fica truncada, que é onde um
    // erro de recorte apareceria.
    for (std::int16_t bh : {std::int16_t(120), std::int16_t(40), std::int16_t(32),
                            std::int16_t(17), std::int16_t(1)}) {
        const std::vector<Color> banded = render(bh, 0);
        const test::ImageDiff d = test::compare(full.data(), banded.data(), kW, kH);

        CAPTURE(bh);
        CAPTURE(d.differing);
        CAPTURE(d.first_x);
        CAPTURE(d.first_y);
        if (!d.identical()) {
            test::dump_failure("banding_full.ppm", full.data(), kW, kH);
            test::dump_failure("banding_banded.ppm", banded.data(), kW, kH);
        }
        CHECK(d.identical());
    }
}

TEST_CASE("a invariância de banda vale em quadros animados") {
    // O padrão desliza com o número do quadro; um erro que só aparecesse com os
    // retângulos numa certa posição passaria despercebido testando só o quadro 0.
    for (int frame : {1, 7, 33, 100}) {
        const std::vector<Color> full   = render(kH, frame);
        const std::vector<Color> banded = render(40, frame);
        CAPTURE(frame);
        CHECK(test::compare(full.data(), banded.data(), kW, kH).identical());
    }
}

TEST_CASE("padrão de teste bate com a referência em disco") {
    const std::vector<Color> got = render(kH, 0);
    const std::string        ref = test::golden_path("testpattern_320x240_f0.ppm");

    std::vector<Color> expected;
    int                ew = 0, eh = 0;
    if (!headless::load_ppm(ref.c_str(), expected, ew, eh)) {
        // Primeira execução: grava a referência e falha de propósito, para que
        // ninguém a aceite sem olhar. Regenerar é apagar o arquivo e rodar de novo.
        headless::save_ppm(ref.c_str(), got.data(), kW, kH);
        FAIL("referência ausente; gerada em " << ref << " — inspecione e rode de novo");
    }

    REQUIRE(ew == kW);
    REQUIRE(eh == kH);

    const test::ImageDiff d = test::compare(expected.data(), got.data(), kW, kH);
    CAPTURE(d.differing);
    CAPTURE(d.percent());
    CAPTURE(d.worst_delta);
    CAPTURE(d.first_x);
    CAPTURE(d.first_y);
    if (!d.identical()) test::dump_failure("testpattern_got.ppm", got.data(), kW, kH);
    CHECK(d.identical());
}

TEST_CASE("o comparador de imagens detecta e localiza diferenças") {
    // O comparador é o que vai sustentar a métrica de qualidade visual em PG II;
    // se ele der falso negativo, todos os testes acima passam por engano.
    std::vector<Color> a(4 * 2, color::kBlack);
    std::vector<Color> b = a;

    CHECK(test::compare(a.data(), b.data(), 4, 2).identical());

    b[1 * 4 + 2] = color::kWhite;
    const test::ImageDiff d = test::compare(a.data(), b.data(), 4, 2);
    CHECK_FALSE(d.identical());
    CHECK(d.differing == 1);
    CHECK(d.total == 8);
    CHECK(d.first_x == 2);
    CHECK(d.first_y == 1);
    CHECK(d.worst_delta == 255);
    CHECK(d.percent() == doctest::Approx(12.5));
}

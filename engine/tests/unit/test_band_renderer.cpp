#include <doctest.h>

#include <vector>

#include "e3d/core/band_renderer.hpp"
#include "headless/headless_display.hpp"

using namespace e3d;

TEST_CASE("band_count arredonda para cima") {
    CHECK(band_count(240, 240) == 1);
    CHECK(band_count(240, 40) == 6);
    CHECK(band_count(240, 120) == 2);
    CHECK(band_count(240, 17) == 15);  // 14 bandas de 17 + uma de 2
    CHECK(band_count(240, 1) == 240);
}

TEST_CASE("band_storage_bytes bate com o orçamento do PLANO") {
    CHECK(band_storage_bytes(320, 240) == 153600u);  // quadro inteiro: 150 KB
    CHECK(band_storage_bytes(320, 40) == 25600u);    // banda: 25 KB
}

TEST_CASE("render_banded cobre toda a tela exatamente uma vez") {
    constexpr std::int16_t kW = 32, kH = 20;
    headless::HeadlessDisplay disp(kW, kH);

    for (std::int16_t bh : {std::int16_t(20), std::int16_t(10), std::int16_t(7),
                            std::int16_t(3), std::int16_t(1)}) {
        std::vector<Color> band(static_cast<std::size_t>(kW) * static_cast<std::size_t>(bh));
        std::vector<int>   visits(static_cast<std::size_t>(kW) * static_cast<std::size_t>(kH), 0);

        render_banded(disp, band.data(), bh, [&](Framebuffer& fb) {
            for (int y = fb.y0; y < fb.y_end(); ++y)
                for (int x = 0; x < fb.w; ++x)
                    ++visits[static_cast<std::size_t>(y * kW + x)];
        });

        CAPTURE(bh);
        CHECK(disp.bands_last_frame() == band_count(kH, bh));
        for (int v : visits) REQUIRE(v == 1);
    }
}

TEST_CASE("a última banda é truncada quando a altura não é múltipla") {
    // 20 linhas em bandas de 7: 7 + 7 + 6. Se a última não fosse truncada, o
    // present escreveria além do fim do framebuffer do display.
    constexpr std::int16_t kW = 8, kH = 20, kBand = 7;
    headless::HeadlessDisplay disp(kW, kH);
    std::vector<Color> band(static_cast<std::size_t>(kW) * kBand);

    std::vector<int> heights;
    render_banded(disp, band.data(), kBand, [&](Framebuffer& fb) { heights.push_back(fb.h); });

    REQUIRE(heights.size() == 3);
    CHECK(heights[0] == 7);
    CHECK(heights[1] == 7);
    CHECK(heights[2] == 6);
}

TEST_CASE("o conteúdo escrito chega ao display na linha certa") {
    constexpr std::int16_t kW = 4, kH = 6, kBand = 2;
    headless::HeadlessDisplay disp(kW, kH);
    std::vector<Color> band(static_cast<std::size_t>(kW) * kBand);

    // Cada linha recebe uma cor derivada do seu y absoluto.
    render_banded(disp, band.data(), kBand, [&](Framebuffer& fb) {
        for (int y = fb.y0; y < fb.y_end(); ++y) {
            Color* r = fb.row(y);
            for (int x = 0; x < fb.w; ++x) r[x] = static_cast<Color>(0x100 + y);
        }
    });

    const Color* out = disp.pixels();
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x)
            REQUIRE(out[static_cast<std::size_t>(y * kW + x)] == static_cast<Color>(0x100 + y));

    CHECK(disp.frames() == 1);
}

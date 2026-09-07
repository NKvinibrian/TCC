// Testes golden do pipeline geométrico (F2).
//
// A invariância de banda aqui é mais valiosa que no padrão de teste da F0: o
// caminho agora envolve recorte, projeção e um rasterizador com estado
// incremental. Foi exatamente este teste que revelou que o Bresenham recortado
// na fronteira da banda escolhe pixels diferentes conforme o fatiamento.
#include <doctest.h>

#include <vector>

#include "e3d/core/band_renderer.hpp"
#include "e3d/core/camera.hpp"
#include "e3d/dev/shapes.hpp"
#include "e3d/dev/wireframe.hpp"
#include "headless/headless_display.hpp"
#include "headless/ppm.hpp"
#include "support/image.hpp"

using namespace e3d;

namespace {

constexpr std::int16_t kW = 320;
constexpr std::int16_t kH = 240;

constexpr auto        kCubeData = dev::make_cube<float>(1.0f);
const MeshView<float> kCube     = dev::view_of(kCubeData);

template <bool kCull>
std::vector<Color> render_cube(std::int16_t band_height, int frame) {
    headless::HeadlessDisplay        disp(kW, kH);
    std::vector<Color>               band(static_cast<std::size_t>(kW) *
                             static_cast<std::size_t>(band_height));
    std::vector<CameraVertex<float>> scratch(kCube.vertex_count);
    GeometryStats                    stats;

    const Camera<float> cam = orbit_camera<float>(
        frame, 5.0f, 1.8f, angle_from_degrees(0.7), static_cast<float>(kW) / kH);
    const Mat4<float> model = model_matrix<float>(
        {0, 0, 0}, static_cast<Angle>(frame * 137), static_cast<Angle>(frame * 211), 0,
        {1, 1, 1});
    const Mat4<float> mv   = cam.view() * model;
    const Mat4<float> proj = cam.projection();

    render_banded(disp, band.data(), band_height, [&](Framebuffer& fb) {
        fb.clear(rgb(12, 14, 20));
        dev::draw_wireframe<float, kCull>(fb, kCube, mv, proj, kW, kH, scratch.data(),
                                          rgb(120, 230, 170), stats);
    });
    return std::vector<Color>(disp.pixels(), disp.pixels() + disp.pixel_count());
}

}  // namespace

TEST_CASE("o cubo em arame não depende do fatiamento em bandas") {
    for (int frame : {0, 40, 95, 217}) {
        const std::vector<Color> ref = render_cube<true>(kH, frame);
        for (std::int16_t bh : {std::int16_t(120), std::int16_t(40), std::int16_t(32),
                                std::int16_t(17), std::int16_t(1)}) {
            const std::vector<Color> got = render_cube<true>(bh, frame);
            const test::ImageDiff    d   = test::compare(ref.data(), got.data(), kW, kH);
            CAPTURE(frame);
            CAPTURE(bh);
            CAPTURE(d.differing);
            CAPTURE(d.first_x);
            CAPTURE(d.first_y);
            if (!d.identical()) {
                test::dump_failure("cubo_full.ppm", ref.data(), kW, kH);
                test::dump_failure("cubo_banded.ppm", got.data(), kW, kH);
            }
            REQUIRE(d.identical());
        }
    }
}

TEST_CASE("o culling muda a imagem, e para menos") {
    // Se as duas imagens fossem iguais, o culling não estaria fazendo nada; se a
    // com culling tivesse MAIS pixels desenhados, estaria descartando o lado
    // errado. As faces de trás só acrescentam arestas.
    const std::vector<Color> com  = render_cube<true>(kH, 40);
    const std::vector<Color> sem  = render_cube<false>(kH, 40);
    const Color              fundo = rgb(12, 14, 20);

    auto desenhados = [&](const std::vector<Color>& v) {
        std::size_t n = 0;
        for (Color c : v)
            if (c != fundo) ++n;
        return n;
    };

    CHECK_FALSE(test::compare(com.data(), sem.data(), kW, kH).identical());
    CHECK(desenhados(com) < desenhados(sem));
    CHECK(desenhados(com) > 0);
}

TEST_CASE("cubo em arame bate com a referência em disco") {
    const std::vector<Color> got = render_cube<true>(kH, 40);
    const std::string        ref = test::golden_path("cubo_wireframe_320x240_f40.ppm");

    std::vector<Color> expected;
    int                ew = 0, eh = 0;
    if (!headless::load_ppm(ref.c_str(), expected, ew, eh)) {
        headless::save_ppm(ref.c_str(), got.data(), kW, kH);
        FAIL("referência ausente; gerada em " << ref << " — inspecione e rode de novo");
    }
    REQUIRE(ew == kW);
    REQUIRE(eh == kH);

    const test::ImageDiff d = test::compare(expected.data(), got.data(), kW, kH);
    CAPTURE(d.differing);
    CAPTURE(d.percent());
    if (!d.identical()) test::dump_failure("cubo_got.ppm", got.data(), kW, kH);
    CHECK(d.identical());
}

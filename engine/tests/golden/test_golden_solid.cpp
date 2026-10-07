// Testes golden do rasterizador de triângulos (F3).
//
// O teste central é a EQUIVALÊNCIA: as duas variantes de rasterização precisam
// produzir imagem idêntica sobre a cena inteira, não só sobre triângulos
// isolados. É o que autoriza a atribuir qualquer diferença de tempo medida no
// experimento à estratégia de travessia (R6).
#include <doctest.h>

#include <vector>

#include "e3d/core/band_renderer.hpp"
#include "e3d/core/camera.hpp"
#include "e3d/dev/shapes.hpp"
#include "e3d/pipeline/renderer.hpp"
#include "e3d/shade/flat.hpp"
#include "e3d/shade/light.hpp"
#include "e3d/visibility/z_buffer.hpp"
#include "e3d/raster/edge_function.hpp"
#include "e3d/raster/scanline.hpp"
#include "headless/headless_display.hpp"
#include "headless/ppm.hpp"
#include "support/image.hpp"

using namespace e3d;

namespace {

constexpr std::int16_t kW = 320;
constexpr std::int16_t kH = 240;

constexpr auto        kCubeData = dev::make_cube<float>(1.0f);
const MeshView<float> kCube     = dev::view_of(kCubeData);

template <class R, bool kCull>
struct CfgOf {
    using Scalar     = float;
    using Raster     = R;
    using Visibility = ZBuffer;
    using Shader     = FlatShader<float>;
    static constexpr bool kBackfaceCull = kCull;
};

inline Color face_color(int face) noexcept {
    static constexpr Color kPalette[6] = {
        rgb(220, 80, 70),  rgb(90, 190, 120), rgb(80, 130, 220),
        rgb(230, 180, 70), rgb(180, 100, 210), rgb(70, 200, 200)};
    return kPalette[(face / 2) % 6];
}

template <class Raster, bool kCull>
std::vector<Color> render(std::int16_t band_height, int frame) {
    using C = CfgOf<Raster, kCull>;
    headless::HeadlessDisplay        disp(kW, kH);
    std::vector<Color>               band(static_cast<std::size_t>(kW) *
                             static_cast<std::size_t>(band_height));
    std::vector<CameraVertex<float>> scratch(kCube.vertex_count);
    std::vector<float>               inten(kCube.vertex_count);
    std::vector<ScreenTri<float>>    tris(kCube.triangle_count * kMaxTrisPerInput);
    std::vector<Depth>               depth(static_cast<std::size_t>(kW) *
                           static_cast<std::size_t>(band_height));
    RenderStats                      stats;

    const Camera<float> cam = orbit_camera<float>(
        frame, 5.0f, 1.8f, angle_from_degrees(0.7), static_cast<float>(kW) / kH);
    const Mat4<float> model = model_matrix<float>(
        {0, 0, 0}, static_cast<Angle>(frame * 137), static_cast<Angle>(frame * 211), 0,
        {1, 1, 1});
    const Mat4<float> mv   = cam.view() * model;
    const Mat4<float> proj = cam.projection();

    typename Renderer<C>::Buffers b;
    b.vertices     = scratch.data();
    b.triangles    = tris.data();
    b.tri_capacity = static_cast<int>(tris.size());
    b.depth        = depth.data();
    b.intensity    = inten.data();

    Renderer<C> r(b);
    r.begin_frame(kCube, mv, proj, kW, kH, neutral_lighting<float>(), stats);

    render_banded(disp, band.data(), band_height, [&](Framebuffer& fb) {
        fb.clear(rgb(12, 14, 20));
        r.draw_band(fb, stats, [](FlatShader<float>& sh, const ScreenTri<float>& st) {
            sh.base = face_color(st.face);
        });
    });
    return std::vector<Color>(disp.pixels(), disp.pixels() + disp.pixel_count());
}

}  // namespace

TEST_CASE("scanline e função de aresta produzem a mesma imagem") {
    for (int frame : {0, 17, 40, 95, 217, 613}) {
        const std::vector<Color> e = render<EdgeFunctionRaster, true>(kH, frame);
        const std::vector<Color> s = render<ScanlineRaster, true>(kH, frame);
        const test::ImageDiff    d = test::compare(e.data(), s.data(), kW, kH);
        CAPTURE(frame);
        CAPTURE(d.differing);
        CAPTURE(d.first_x);
        CAPTURE(d.first_y);
        if (!d.identical()) {
            test::dump_failure("solido_edge.ppm", e.data(), kW, kH);
            test::dump_failure("solido_scanline.ppm", s.data(), kW, kH);
        }
        REQUIRE(d.identical());
    }
}

TEST_CASE("a equivalência vale também sem backface culling") {
    // Sem culling os triângulos de trás chegam com orientação invertida. Se a
    // normalização de orientação do setup divergisse entre as variantes, é aqui
    // que apareceria.
    for (int frame : {0, 40, 217}) {
        const std::vector<Color> e = render<EdgeFunctionRaster, false>(kH, frame);
        const std::vector<Color> s = render<ScanlineRaster, false>(kH, frame);
        CAPTURE(frame);
        REQUIRE(test::compare(e.data(), s.data(), kW, kH).identical());
    }
}

TEST_CASE("o cubo sólido não depende do fatiamento em bandas") {
    for (int frame : {0, 40, 217}) {
        const std::vector<Color> ref = render<EdgeFunctionRaster, true>(kH, frame);
        for (std::int16_t bh : {std::int16_t(120), std::int16_t(40), std::int16_t(32),
                                std::int16_t(17), std::int16_t(1)}) {
            CAPTURE(frame);
            CAPTURE(bh);
            REQUIRE(test::compare(ref.data(), render<EdgeFunctionRaster, true>(bh, frame).data(),
                                  kW, kH)
                        .identical());
            REQUIRE(test::compare(ref.data(), render<ScanlineRaster, true>(bh, frame).data(), kW,
                                  kH)
                        .identical());
        }
    }
}

TEST_CASE("cubo sólido bate com a referência em disco") {
    const std::vector<Color> got = render<EdgeFunctionRaster, true>(kH, 40);
    const std::string        ref = test::golden_path("cubo_solido_320x240_f40.ppm");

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
    if (!d.identical()) test::dump_failure("solido_got.ppm", got.data(), kW, kH);
    CHECK(d.identical());
}

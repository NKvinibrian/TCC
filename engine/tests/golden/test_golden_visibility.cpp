// Testes de visibilidade sobre cenas completas (F4).
//
// O teste central não é "as duas variantes concordam" — elas NÃO concordam, e é
// justamente essa a questão de pesquisa. O documento (§2.2.2 e §4.6) decidiu
// tratar as falhas do algoritmo do pintor como objeto de avaliação, não como
// condição descartada de antemão. Estes testes:
//
//   1. verificam que as duas concordam onde devem (objetos convexos separados);
//   2. produzem o ciclo de oclusão sob demanda e QUANTIFICAM a divergência.
//
// O (2) é o insumo direto da métrica de qualidade visual proposta no PLANO.md:
// percentual de pixels divergentes contra a configuração de referência.
#include <doctest.h>

#include <vector>

#include "e3d/core/band_renderer.hpp"
#include "e3d/core/camera.hpp"
#include "e3d/dev/shapes.hpp"
#include "e3d/pipeline/renderer.hpp"
#include "e3d/raster/edge_function.hpp"
#include "e3d/raster/scanline.hpp"
#include "e3d/shade/flat.hpp"
#include "e3d/shade/light.hpp"
#include "e3d/visibility/paint_order.hpp"
#include "e3d/visibility/z_buffer.hpp"
#include "headless/headless_display.hpp"
#include "headless/ppm.hpp"
#include "support/image.hpp"

using namespace e3d;

namespace {

constexpr std::int16_t kW = 320;
constexpr std::int16_t kH = 240;

// Uma configuração do desenho fatorial, montada localmente para que os testes
// possam variar fatores sem depender das macros de compilação.
template <class Vis, class Rast = EdgeFunctionRaster, bool kCull = true>
struct Cfg {
    using Scalar     = float;
    using Raster     = Rast;
    using Visibility = Vis;
    using Shader     = FlatShader<float>;
    static constexpr bool kBackfaceCull = kCull;
};

inline Color face_color(int face) noexcept {
    static constexpr Color kPalette[6] = {
        rgb(220, 80, 70),  rgb(90, 190, 120), rgb(80, 130, 220),
        rgb(230, 180, 70), rgb(180, 100, 210), rgb(70, 200, 200)};
    return kPalette[(face / 2) % 6];
}

template <class C>
std::vector<Color> render(const MeshView<float>& mesh, const Mat4<float>& mv,
                          const Mat4<float>& proj, std::int16_t band_h, RenderStats& stats) {
    headless::HeadlessDisplay disp(kW, kH);
    std::vector<Color>        band(static_cast<std::size_t>(kW) *
                            static_cast<std::size_t>(band_h));
    std::vector<CameraVertex<float>> verts(mesh.vertex_count);
    std::vector<float>               inten(mesh.vertex_count);
    std::vector<ScreenTri<float>>    tris(mesh.triangle_count * kMaxTrisPerInput);
    std::vector<Depth>               depth(static_cast<std::size_t>(kW) *
                           static_cast<std::size_t>(band_h));

    typename Renderer<C>::Buffers b;
    b.vertices     = verts.data();
    b.triangles    = tris.data();
    b.tri_capacity = static_cast<int>(tris.size());
    b.depth        = depth.data();
    b.intensity    = inten.data();

    Renderer<C> r(b);
    stats.reset();
    r.begin_frame(mesh, mv, proj, kW, kH, neutral_lighting<float>(), stats);

    render_banded(disp, band.data(), band_h, [&](Framebuffer& fb) {
        fb.clear(rgb(12, 14, 20));
        r.draw_band(fb, stats, [](FlatShader<float>& sh, const ScreenTri<float>& st) {
            sh.base = face_color(st.face);
        });
    });
    return std::vector<Color>(disp.pixels(), disp.pixels() + disp.pixel_count());
}

Camera<float> camera(float dist) {
    Camera<float> cam;
    cam.eye    = {dist * 0.6f, dist * 0.45f, dist};
    cam.center = {0, 0, 0};
    cam.up     = {0, 1, 0};
    cam.aspect = static_cast<float>(kW) / kH;
    cam.z_near = 0.5f;
    cam.z_far  = 60.0f;
    return cam;
}

}  // namespace

TEST_CASE("num objeto convexo as duas variantes concordam exatamente") {
    // Cubo isolado com culling: nenhuma face oculta chega ao rasterizador, e
    // qualquer critério de visibilidade produz a mesma imagem. Se divergissem
    // AQUI, o problema estaria na implementação, não no algoritmo.
    constexpr auto        cube = dev::make_cube<float>(1.0f);
    const MeshView<float> mesh = dev::view_of(cube);
    const Camera<float>   cam  = camera(6.0f);

    RenderStats sp, sz;
    const auto  paint = render<Cfg<PaintOrder>>(mesh, cam.view(), cam.projection(), kH, sp);
    const auto  zbuf  = render<Cfg<ZBuffer>>(mesh, cam.view(), cam.projection(), kH, sz);

    const test::ImageDiff d = test::compare(paint.data(), zbuf.data(), kW, kH);
    CAPTURE(d.differing);
    CHECK(d.identical());
    CHECK(sp.rasterized == 6);
    CHECK(sz.rasterized == 6);
}

TEST_CASE("o z-buffer dispensa a ordenação e o paint order não") {
    constexpr auto        cube = dev::make_cube<float>(1.0f);
    const MeshView<float> mesh = dev::view_of(cube);
    CHECK(PaintOrder::kNeedsSort);
    CHECK_FALSE(ZBuffer::kNeedsSort);
    // E o z-buffer resolve mesmo sem culling, onde as faces de trás chegam
    // misturadas às da frente.
    const Camera<float> cam = camera(6.0f);
    RenderStats         com, sem;
    const auto z_com = render<Cfg<ZBuffer, EdgeFunctionRaster, true>>(mesh, cam.view(),
                                                                     cam.projection(), kH, com);
    const auto z_sem = render<Cfg<ZBuffer, EdgeFunctionRaster, false>>(mesh, cam.view(),
                                                                       cam.projection(), kH, sem);
    CHECK(com.rasterized == 6);
    CHECK(sem.rasterized == 12);
    // Com z-buffer, ligar ou desligar o culling deveria mudar apenas o trabalho,
    // não a imagem — a propriedade que o documento (§2.7.3) enuncia como "sem
    // impacto perceptível na qualidade visual final".
    //
    // ACHADO: a igualdade não é exata. Nesta cena UM pixel em 76.800 (0,0013%)
    // diverge, e ele fica sobre a aresta em que duas faces do cubo se encontram.
    //
    // Mecanismo: as duas faces têm ali profundidades que ARREDONDAM PARA O MESMO
    // valor de 16 bits. Em empate o teste estrito `<` dá o pixel a quem chegou
    // primeiro, e ligar o culling muda a ordem de submissão. Ou seja: a palavra
    // "perceptível" do documento está correta, mas a igualdade estrita não —
    // existe um efeito mensurável, e ele vem da quantização do z-buffer, não do
    // culling em si.
    //
    // Isso é resultado a reportar no Cap. 5, não defeito a esconder. O limite
    // abaixo é apertado o bastante (7 pixels) para pegar uma regressão real de
    // ordenação, e frouxo o bastante para tolerar o empate de quantização.
    const test::ImageDiff d = test::compare(z_com.data(), z_sem.data(), kW, kH);
    CAPTURE(d.differing);
    CAPTURE(d.percent());
    CAPTURE(d.first_x);
    CAPTURE(d.first_y);
    if (d.percent() >= 0.01) {
        test::dump_failure("cull_com.ppm", z_com.data(), kW, kH);
        test::dump_failure("cull_sem.ppm", z_sem.data(), kW, kH);
    }
    CHECK(d.percent() < 0.01);
}

TEST_CASE("interpenetração: o paint order falha e o z-buffer resolve") {
    // Documento, §2.2.2, primeira falha listada: triângulos que se intersectam.
    // Nenhuma ordem por triângulo inteiro acerta, porque parte de um triângulo
    // está à frente do vizinho e parte atrás.
    constexpr auto        cyc  = dev::make_interpenetration<float>();
    const MeshView<float> mesh = dev::view_of(cyc);
    const Camera<float>   cam  = camera(7.0f);

    // Sem culling: as três lâminas precisam aparecer independente da orientação.
    RenderStats sp, sz;
    const auto  paint = render<Cfg<PaintOrder, EdgeFunctionRaster, false>>(
        mesh, cam.view(), cam.projection(), kH, sp);
    const auto zbuf = render<Cfg<ZBuffer, EdgeFunctionRaster, false>>(
        mesh, cam.view(), cam.projection(), kH, sz);

    REQUIRE(sp.rasterized == 3);
    REQUIRE(sz.rasterized == 3);

    const test::ImageDiff d = test::compare(zbuf.data(), paint.data(), kW, kH);
    CAPTURE(d.differing);
    CAPTURE(d.percent());

    // Grava as duas imagens sempre, não só em falha: são material do Cap. 5.
    test::dump_failure("interp_paint.ppm", paint.data(), kW, kH);
    test::dump_failure("interp_zbuffer.ppm", zbuf.data(), kW, kH);

    // A divergência precisa ser real e mensurável — é o artefato que o
    // documento se propõe a quantificar.
    CHECK_FALSE(d.identical());
    CHECK(d.percent() > 0.5);
}

TEST_CASE("cena composta: objetos sobrepostos sem interpenetração") {
    // Quatro cubos separados. A ordenação por centróide é válida aqui, então as
    // duas variantes devem concordar — o contraponto ao ciclo de oclusão.
    constexpr auto        sc   = dev::make_composite<float>();
    const MeshView<float> mesh = dev::view_of(sc);
    const Camera<float>   cam  = camera(8.0f);

    RenderStats sp, sz;
    const auto  paint = render<Cfg<PaintOrder>>(mesh, cam.view(), cam.projection(), kH, sp);
    const auto  zbuf  = render<Cfg<ZBuffer>>(mesh, cam.view(), cam.projection(), kH, sz);

    CHECK(sp.rasterized == sz.rasterized);
    CHECK(sp.rasterized > 12);  // vários cubos, várias faces visíveis

    const test::ImageDiff d = test::compare(zbuf.data(), paint.data(), kW, kH);
    CAPTURE(d.differing);
    CAPTURE(d.percent());
    test::dump_failure("composta_paint.ppm", paint.data(), kW, kH);
    test::dump_failure("composta_zbuffer.ppm", zbuf.data(), kW, kH);
    // Tolerância pequena, não zero: a ordenação por centróide pode errar em
    // triângulos vizinhos quase coplanares, e o número exato é resultado a
    // reportar, não a esconder.
    CHECK(d.percent() < 2.0);
}

TEST_CASE("visibilidade não depende do fatiamento nem do rasterizador") {
    constexpr auto        sc   = dev::make_composite<float>();
    const MeshView<float> mesh = dev::view_of(sc);
    const Camera<float>   cam  = camera(8.0f);
    RenderStats           st;

    const auto ref_z = render<Cfg<ZBuffer>>(mesh, cam.view(), cam.projection(), kH, st);
    const auto ref_p = render<Cfg<PaintOrder>>(mesh, cam.view(), cam.projection(), kH, st);

    for (std::int16_t bh : {std::int16_t(120), std::int16_t(40), std::int16_t(17)}) {
        CAPTURE(bh);
        REQUIRE(test::compare(ref_z.data(),
                              render<Cfg<ZBuffer>>(mesh, cam.view(), cam.projection(), bh, st)
                                  .data(),
                              kW, kH)
                    .identical());
        REQUIRE(test::compare(ref_p.data(),
                              render<Cfg<PaintOrder>>(mesh, cam.view(), cam.projection(), bh, st)
                                  .data(),
                              kW, kH)
                    .identical());
    }

    // E trocar o rasterizador não altera nenhuma das duas.
    REQUIRE(test::compare(
                ref_z.data(),
                render<Cfg<ZBuffer, ScanlineRaster>>(mesh, cam.view(), cam.projection(), kH, st)
                    .data(),
                kW, kH)
                .identical());
    REQUIRE(test::compare(
                ref_p.data(),
                render<Cfg<PaintOrder, ScanlineRaster>>(mesh, cam.view(), cam.projection(), kH, st)
                    .data(),
                kW, kH)
                .identical());
}

TEST_CASE("ciclo de oclusão: nenhuma ordem back-to-front é correta") {
    // Documento, §2.2.2 e Figura 6, segunda falha listada. Diferente da
    // interpenetração, as lâminas não se atravessam — em cada canto estão
    // separadas em profundidade. Ainda assim a relação "está à frente de" é
    // cíclica, e nenhuma ordenação por triângulo pode acertar.
    constexpr auto        cyc  = dev::make_occlusion_cycle<float>();
    const MeshView<float> mesh = dev::view_of(cyc);

    Camera<float> cam;
    cam.eye    = {0, 0, 9};  // de frente, para que o ciclo fique legível
    cam.center = {0, 0, 0};
    cam.up     = {0, 1, 0};
    cam.aspect = static_cast<float>(kW) / kH;
    cam.z_near = 0.5f;
    cam.z_far  = 60.0f;

    RenderStats sp, sz;
    const auto  paint = render<Cfg<PaintOrder, EdgeFunctionRaster, false>>(
        mesh, cam.view(), cam.projection(), kH, sp);
    const auto zbuf = render<Cfg<ZBuffer, EdgeFunctionRaster, false>>(
        mesh, cam.view(), cam.projection(), kH, sz);

    REQUIRE(sp.rasterized == 6);  // 3 lâminas de 2 triângulos
    REQUIRE(sz.rasterized == 6);

    const test::ImageDiff d = test::compare(zbuf.data(), paint.data(), kW, kH);
    CAPTURE(d.differing);
    CAPTURE(d.percent());
    test::dump_failure("ciclo_paint.ppm", paint.data(), kW, kH);
    test::dump_failure("ciclo_zbuffer.ppm", zbuf.data(), kW, kH);

    CHECK_FALSE(d.identical());
    CHECK(d.percent() > 0.3);
}

TEST_CASE("no ciclo de oclusão os centróides empatam em profundidade") {
    // A construção torna a impossibilidade aritmética, não só visual: cada
    // lâmina vai de z = 0 a z = 1, então todas têm o mesmo z de centróide. O
    // critério de ordenação do algoritmo do pintor não tem como desempatá-las —
    // a ordem resultante vem do algoritmo de ordenação, não da geometria.
    constexpr auto        cyc  = dev::make_occlusion_cycle<float>();
    const MeshView<float> mesh = dev::view_of(cyc);

    Camera<float> cam;
    cam.eye    = {0, 0, 9};
    cam.center = {0, 0, 0};
    cam.up     = {0, 1, 0};

    std::vector<CameraVertex<float>> verts(mesh.vertex_count);
    transform_vertices(mesh, cam.view(), verts.data());

    // Centróide de cada lâmina (dois triângulos formam um quadrilátero).
    float z_lamina[3];
    for (int l = 0; l < 3; ++l) {
        float soma = 0.0f;
        for (int v = 0; v < 4; ++v) soma += verts[static_cast<std::size_t>(l * 4 + v)].pos.z;
        z_lamina[l] = soma / 4.0f;
    }
    CHECK(z_lamina[0] == doctest::Approx(z_lamina[1]).epsilon(1e-4));
    CHECK(z_lamina[1] == doctest::Approx(z_lamina[2]).epsilon(1e-4));
}

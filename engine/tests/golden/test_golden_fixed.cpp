// Teste diferencial: float contra Q16.16 (F1b).
//
// É o teste mais importante do fator "Aritmética", e o que o PLANO.md propõe
// promover a métrica de qualidade visual do Cap. 5: percentual de pixels
// divergentes contra a configuração de referência.
//
// A comparação NÃO exige igualdade. Ponto fixo tem resolução 1,53e-5 e trunca a
// cada multiplicação; alguma divergência é esperada e é justamente o custo que o
// experimento quer quantificar. O que os testes exigem é que ela seja PEQUENA e
// LOCALIZADA — divergência concentrada em bordas de triângulo é ruído de
// quantização; divergência espalhada seria geometria errada.
#include <doctest.h>

#include <vector>

#include "e3d/core/band_renderer.hpp"
#include "e3d/core/camera.hpp"
#include "e3d/dev/shapes.hpp"
#include "e3d/math/fixed.hpp"
#include "e3d/pipeline/renderer.hpp"
#include "e3d/raster/edge_function.hpp"
#include "e3d/raster/scanline.hpp"
#include "e3d/shade/flat.hpp"
#include "e3d/shade/gouraud.hpp"
#include "e3d/shade/light.hpp"
#include "e3d/visibility/paint_order.hpp"
#include "e3d/visibility/z_buffer.hpp"
#include "headless/headless_display.hpp"
#include "support/image.hpp"

using namespace e3d;

namespace {

constexpr std::int16_t kW = 320;
constexpr std::int16_t kH = 240;

template <class S, class Shad, class Vis = ZBuffer, class Rast = EdgeFunctionRaster>
struct Cfg {
    using Scalar     = S;
    using Raster     = Rast;
    using Visibility = Vis;
    using Shader     = Shad;
    static constexpr bool kBackfaceCull = true;
};

constexpr Color kMaterial = rgb(210, 200, 190);

// Iluminação equivalente nos dois tipos: as constantes vêm dos mesmos literais.
template <class S>
Lighting<S> luz() {
    using T = ScalarTraits<S>;
    Lighting<S> l;
    l.ambient   = T::from_float(0.18f);
    l.count     = 2;
    l.shininess = 16;
    l.lights[0] = {normalize(Vec3<S>{T::from_float(0.4f), T::from_float(0.7f),
                                     T::from_float(0.6f)}),
                   T::from_float(0.85f)};
    l.lights[1] = {normalize(Vec3<S>{T::from_float(-0.5f), T::from_float(-0.2f),
                                     T::from_float(0.4f)}),
                   T::from_float(0.25f)};
    return l;
}

template <class C>
std::vector<Color> render(const MeshView<typename C::Scalar>& mesh, float dist, int frame) {
    using S = typename C::Scalar;
    using T = ScalarTraits<S>;

    Camera<S> cam = orbit_camera<S>(frame, T::from_float(dist), T::from_float(dist * 0.3f),
                                    angle_from_degrees(0.7),
                                    T::from_float(static_cast<float>(kW) / kH));
    cam.z_near    = T::from_float(0.5f);
    cam.z_far     = T::from_int(60);

    headless::HeadlessDisplay     disp(kW, kH);
    std::vector<Color>            band(static_cast<std::size_t>(kW) * kH);
    std::vector<CameraVertex<S>>  verts(mesh.vertex_count);
    std::vector<S>                inten(mesh.vertex_count);
    std::vector<ScreenTri<S>>     tris(static_cast<std::size_t>(mesh.triangle_count) *
                                   kMaxTrisPerInput);
    std::vector<Depth>            depth(static_cast<std::size_t>(kW) * kH);
    RenderStats                   stats;

    typename Renderer<C>::Buffers b;
    b.vertices     = verts.data();
    b.triangles    = tris.data();
    b.tri_capacity = static_cast<int>(tris.size());
    b.depth        = depth.data();
    b.intensity    = inten.data();

    Renderer<C> r(b);
    r.begin_frame(mesh, cam.view(), cam.projection(), kW, kH, luz<S>(), stats);
    render_banded(disp, band.data(), kH, [&](Framebuffer& fb) {
        fb.clear(rgb(12, 14, 20));
        r.draw_band(fb, stats, [](typename C::Shader& sh, const ScreenTri<S>&) {
            sh.base = kMaterial;
        });
    });
    return std::vector<Color>(disp.pixels(), disp.pixels() + disp.pixel_count());
}

// Fração dos pixels divergentes que são SOLTOS NO INTERIOR: sem vizinho
// divergente e no meio de uma região uniforme da referência.
//
// A divergência benigna tem sempre uma de duas marcas. Ou é AGRUPADA — uma face
// inteira cuja iluminação caiu no degrau de quantização vizinho —, ou está NA
// BORDA — a aresta caindo meio pixel para o lado, porque os vértices projetam
// em posições que diferem na última casa de Q28.4. Um pixel solto no interior
// de uma face não tem explicação de arredondamento: seria geometria ou cor
// indo para outro lugar, e aí o ponto fixo estaria quebrado, não impreciso.
double soltos_no_interior(const std::vector<Color>& ref, const std::vector<Color>& alt) {
    const auto at = [](int x, int y) { return static_cast<std::size_t>(y * kW + x); };
    int        total = 0, soltos = 0;
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            if (ref[at(x, y)] == alt[at(x, y)]) continue;
            ++total;
            bool agrupado = false, borda = false;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    if (dx == 0 && dy == 0) continue;
                    const int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= kW || ny >= kH) continue;
                    agrupado |= ref[at(nx, ny)] != alt[at(nx, ny)];
                    borda |= ref[at(nx, ny)] != ref[at(x, y)];
                }
            soltos += !agrupado && !borda;
        }
    return total == 0 ? 0.0 : 100.0 * soltos / total;
}

}  // namespace

TEST_CASE("cubo: float e Q16.16 produzem a mesma imagem, a menos de bordas") {
    constexpr auto cubo_f = dev::make_cube<float>(1.0f);
    constexpr auto cubo_x = dev::make_cube<fx16>(ScalarTraits<fx16>::one());

    for (int frame : {0, 40, 137, 300}) {
        const auto f = render<Cfg<float, FlatShader<float>>>(dev::view_of(cubo_f), 5.0f, frame);
        const auto x = render<Cfg<fx16, FlatShader<fx16>>>(dev::view_of(cubo_x), 5.0f, frame);

        const test::ImageDiff d = test::compare(f.data(), x.data(), kW, kH);
        CAPTURE(frame);
        CAPTURE(d.differing);
        CAPTURE(d.percent());
        CAPTURE(d.worst_delta);
        if (d.percent() > 2.0) {
            test::dump_failure("cubo_float.ppm", f.data(), kW, kH);
            test::dump_failure("cubo_fixo.ppm", x.data(), kW, kH);
        }
        // O CRITÉRIO É O DELTA MÁXIMO, não o percentual.
        //
        // Medido: os quadros 40, 137 e 300 saem BIT A BIT IDÊNTICOS ao caminho
        // float. O quadro 0 diverge em 5,5% dos pixels, mas com delta máximo 4 —
        // que é exatamente um LSB do canal verde de 6 bits, a menor diferença
        // não-nula representável em RGB565. Uma face inteira cujo valor de
        // iluminação cai sobre a fronteira de quantização muda de degrau.
        //
        // Ou seja: o percentual mede quantos pixels tocaram o degrau vizinho, e
        // não o quanto a imagem mudou. Travar o percentual seria travar um
        // detalhe de arredondamento; travar o delta é travar a afirmação que
        // interessa — nenhum pixel é visivelmente diferente.
        REQUIRE(d.worst_delta <= 9);   // no máximo um degrau do canal mais grosso
        REQUIRE(d.percent() < 10.0);   // guarda de regressão, folgada de propósito
    }
}

TEST_CASE("esfera com Gouraud: a divergência continua pequena") {
    // O caso mais exigente: 396 triângulos, normais interpoladas e componente
    // especular — o caminho com mais multiplicações encadeadas, e portanto mais
    // truncamentos acumulados.
    constexpr auto esf_f = dev::make_sphere<float>(1.3f);
    constexpr auto esf_x = dev::make_sphere<fx16>(ScalarTraits<fx16>::from_float(1.3f));

    const auto f = render<Cfg<float, GouraudShader<float>>>(dev::view_of(esf_f), 4.5f, 40);
    const auto x = render<Cfg<fx16, GouraudShader<fx16>>>(dev::view_of(esf_x), 4.5f, 40);

    test::dump_failure("esfera_float.ppm", f.data(), kW, kH);
    test::dump_failure("esfera_fixo.ppm", x.data(), kW, kH);

    const test::ImageDiff d = test::compare(f.data(), x.data(), kW, kH);
    CAPTURE(d.differing);
    CAPTURE(d.percent());
    CAPTURE(d.worst_delta);
    // Medido: 0,20% dos pixels, delta máximo 9. O caminho mais longo do
    // pipeline — 396 triângulos, normais interpoladas, especular — acumula
    // truncamentos e ainda assim fica dentro de um degrau de quantização.
    CHECK(d.worst_delta <= 12);
    CHECK(d.percent() < 2.0);
}

TEST_CASE("a divergência é de quantização ou de borda, não de geometria deslocada") {
    // A distinção que importa. Pixels divergentes AGRUPADOS significam bordas de
    // triângulo caindo um pixel para o lado — ruído de arredondamento. Pixels
    // divergentes ISOLADOS e espalhados significariam que a geometria foi para
    // outro lugar, e aí o ponto fixo estaria quebrado, não impreciso.
    //
    // Esfera com sombreamento plano. O cubo servia até a correção da normal da
    // face em Q16.16 (cull.hpp): o quadro 0, único divergente, passou a sair
    // bit a bit idêntico ao float, e a métrica ficaria vácua. A esfera, com 396
    // faces de orientações variadas, ainda toca fronteiras de quantização —
    // procura-se o primeiro quadro em que as variantes divergem.
    constexpr auto esf_f = dev::make_sphere<float>(1.3f);
    constexpr auto esf_x = dev::make_sphere<fx16>(ScalarTraits<fx16>::from_float(1.3f));

    std::vector<Color> f, x;
    int                quadro = -1;
    for (int q = 0; q < 128 && quadro < 0; q += 8) {
        f = render<Cfg<float, FlatShader<float>>>(dev::view_of(esf_f), 4.5f, q);
        x = render<Cfg<fx16, FlatShader<fx16>>>(dev::view_of(esf_x), 4.5f, q);
        if (!test::compare(f.data(), x.data(), kW, kH).identical()) quadro = q;
    }
    REQUIRE(quadro >= 0);  // guarda contra o teste virar vácuo

    const double soltos = soltos_no_interior(f, x);
    CAPTURE(quadro);
    CAPTURE(test::compare(f.data(), x.data(), kW, kH).differing);
    CAPTURE(soltos);
    // Toda a divergência é agrupada ou de borda: quantização de iluminação em
    // faces inteiras ou arestas caindo meio pixel para o lado, e nenhum pixel
    // solto no interior de uma face.
    CHECK(soltos == 0.0);
}

TEST_CASE("Q16.16 é consistente com ele mesmo entre rasterizadores e bandas") {
    // Trocar o rasterizador ou fatiar a tela não pode alterar a imagem — as
    // mesmas invariantes verificadas em float precisam valer aqui.
    constexpr auto cubo = dev::make_cube<fx16>(ScalarTraits<fx16>::one());
    const auto     mesh = dev::view_of(cubo);

    const auto ref = render<Cfg<fx16, FlatShader<fx16>>>(mesh, 5.0f, 40);
    const auto scan =
        render<Cfg<fx16, FlatShader<fx16>, ZBuffer, ScanlineRaster>>(mesh, 5.0f, 40);
    CHECK(test::compare(ref.data(), scan.data(), kW, kH).identical());
}

TEST_CASE("paint order e z-buffer concordam também em ponto fixo") {
    constexpr auto cubo = dev::make_cube<fx16>(ScalarTraits<fx16>::one());
    const auto     mesh = dev::view_of(cubo);

    const auto z = render<Cfg<fx16, FlatShader<fx16>, ZBuffer>>(mesh, 5.0f, 40);
    const auto p = render<Cfg<fx16, FlatShader<fx16>, PaintOrder>>(mesh, 5.0f, 40);
    CHECK(test::compare(z.data(), p.data(), kW, kH).identical());
}

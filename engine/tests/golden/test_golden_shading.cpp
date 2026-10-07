// Testes de sombreamento sobre cenas completas (F5).
//
// A questão que estes testes respondem é: as duas variantes do fator
// "Sombreamento" produzem o que o documento (§2.3) diz que produzem? Duas
// afirmações verificáveis:
//
//   1. em modelos de faces planas, Gouraud COINCIDE com o plano — porque as
//      normais são por face e não há o que interpolar (§2.3.2);
//   2. em superfícies curvas, o plano é facetado e Gouraud não.
//
// A (2) é medida, não observada: conta-se o número de saltos bruscos de cor
// entre pixels vizinhos. É a mesma máquina que vai produzir a métrica de
// qualidade visual proposta no PLANO.md.
#include <doctest.h>

#include <cstdlib>
#include <vector>

#include "e3d/core/band_renderer.hpp"
#include "e3d/core/camera.hpp"
#include "e3d/dev/shapes.hpp"
#include "e3d/pipeline/renderer.hpp"
#include "e3d/raster/edge_function.hpp"
#include "e3d/raster/scanline.hpp"
#include "e3d/shade/flat.hpp"
#include "e3d/shade/gouraud.hpp"
#include "e3d/shade/light.hpp"
#include "e3d/visibility/z_buffer.hpp"
#include "headless/headless_display.hpp"
#include "headless/ppm.hpp"
#include "support/image.hpp"

using namespace e3d;

namespace {

constexpr std::int16_t kW = 320;
constexpr std::int16_t kH = 240;

constexpr auto        kSphereData = dev::make_sphere<float>(1.3f);
const MeshView<float> kSphere     = dev::view_of(kSphereData);
constexpr auto        kCubeData   = dev::make_cube<float>(1.0f);
const MeshView<float> kCube       = dev::view_of(kCubeData);

// Cor de material ÚNICA. Com cores por face, as fronteiras de material se
// somariam às facetas de iluminação e a métrica de facetamento mediria as duas
// coisas juntas.
constexpr Color kMaterial = rgb(210, 210, 215);

template <class Shad, class Rast = EdgeFunctionRaster>
struct Cfg {
    using Scalar     = float;
    using Raster     = Rast;
    using Visibility = ZBuffer;
    using Shader     = Shad;
    static constexpr bool kBackfaceCull = true;
};

template <class C>
std::vector<Color> render(const MeshView<float>& mesh, const Lighting<float>& luz,
                          std::int16_t band_h, float dist) {
    Camera<float> cam;
    cam.eye    = {dist * 0.35f, dist * 0.3f, dist};
    cam.center = {0, 0, 0};
    cam.up     = {0, 1, 0};
    cam.aspect = static_cast<float>(kW) / kH;
    cam.z_near = 0.5f;
    cam.z_far  = 60.0f;

    headless::HeadlessDisplay        disp(kW, kH);
    std::vector<Color>               band(static_cast<std::size_t>(kW) *
                             static_cast<std::size_t>(band_h));
    std::vector<CameraVertex<float>> verts(mesh.vertex_count);
    std::vector<float>               inten(mesh.vertex_count);
    std::vector<ScreenTri<float>>    tris(static_cast<std::size_t>(mesh.triangle_count) *
                                       kMaxTrisPerInput);
    std::vector<Depth>               depth(static_cast<std::size_t>(kW) *
                           static_cast<std::size_t>(band_h));
    RenderStats                      stats;

    typename Renderer<C>::Buffers b;
    b.vertices     = verts.data();
    b.triangles    = tris.data();
    b.tri_capacity = static_cast<int>(tris.size());
    b.depth        = depth.data();
    b.intensity    = inten.data();

    Renderer<C> r(b);
    r.begin_frame(mesh, cam.view(), cam.projection(), kW, kH, luz, stats);
    render_banded(disp, band.data(), band_h, [&](Framebuffer& fb) {
        fb.clear(rgb(12, 14, 20));
        r.draw_band(fb, stats, [](typename C::Shader& sh, const ScreenTri<float>&) {
            sh.base = kMaterial;
        });
    });
    return std::vector<Color>(disp.pixels(), disp.pixels() + disp.pixel_count());
}

// Estatísticas de variação de cor entre pixels horizontalmente vizinhos,
// ignorando a silhueta contra o fundo.
//
// A PRIMEIRA VERSÃO DESTA MÉTRICA ESTAVA INVERTIDA, e o erro vale registrar.
// Contar "quantos pares mudam de cor" parece medir facetamento e mede o
// contrário: o sombreamento plano produz REGIÕES CONSTANTES, então quase todos
// os pares vizinhos são idênticos; o gradiente do Gouraud muda quase todo pixel.
// Medido na esfera de 396 triângulos:
//
//                    pares idênticos   saltos > 32   salto máximo
//   plano                  92,3%           4,0%          241
//   Gouraud                66,9%           0,4%           99
//
// Facetado não é "muita mudança de cor": é POUCAS mudanças, GRANDES, separando
// regiões constantes. Os discriminantes corretos são portanto o número de saltos
// grandes e a fração de vizinhos idênticos — e eles apontam em direções opostas,
// o que torna o par bem mais robusto que qualquer um sozinho.
struct VarCor {
    int pares      = 0;
    int identicos  = 0;  // delta zero: interior de uma região constante
    int saltos     = 0;  // delta > limiar: fronteira de faceta
    int maior      = 0;
};

VarCor variacao(const std::vector<Color>& img, int limiar) {
    const Color fundo = rgb(12, 14, 20);
    VarCor      v;
    for (int y = 0; y < kH; ++y) {
        for (int x = 1; x < kW; ++x) {
            const Color a = img[static_cast<std::size_t>(y * kW + x - 1)];
            const Color b = img[static_cast<std::size_t>(y * kW + x)];
            if (a == fundo || b == fundo) continue;  // silhueta não conta
            ++v.pares;
            if (a == b) {
                ++v.identicos;
                continue;
            }
            std::uint8_t ar, ag, ab, br, bg, bb;
            to_rgb888(a, ar, ag, ab);
            to_rgb888(b, br, bg, bb);
            const int d = std::abs(ar - br) + std::abs(ag - bg) + std::abs(ab - bb);
            if (d > limiar) ++v.saltos;
            if (d > v.maior) v.maior = d;
        }
    }
    return v;
}

}  // namespace

TEST_CASE("num cubo, Gouraud coincide com o sombreamento plano") {
    // Documento, §2.3.2: "em modelos cujas faces devem permanecer planas, como
    // cubos, mantém-se a normal por triângulo". Com os três vértices de um
    // triângulo compartilhando a mesma normal, a interpolação de Gouraud não tem
    // o que variar — desde que a iluminação não dependa da posição.
    //
    // Por isso o especular é desligado aqui: ele depende do vetor de visão, que
    // varia entre os vértices, e faria as duas técnicas divergirem levemente até
    // num cubo. Esse é justamente o próximo caso de teste.
    Lighting<float> luz = default_lighting<float>();
    luz.shininess       = 0;

    const auto plano   = render<Cfg<FlatShader<float>>>(kCube, luz, kH, 5.0f);
    const auto gouraud = render<Cfg<GouraudShader<float>>>(kCube, luz, kH, 5.0f);

    const test::ImageDiff d = test::compare(plano.data(), gouraud.data(), kW, kH);
    CAPTURE(d.differing);
    CAPTURE(d.percent());
    if (!d.identical()) {
        test::dump_failure("cubo_flat.ppm", plano.data(), kW, kH);
        test::dump_failure("cubo_gouraud.ppm", gouraud.data(), kW, kH);
    }
    CHECK(d.identical());
}

TEST_CASE("com especular, as duas divergem mesmo num cubo") {
    // O especular depende do vetor de visão, que varia ao longo da face. O
    // plano o avalia uma vez no centróide; Gouraud, nos três vértices. A
    // divergência é pequena e real, e explica por que o caso anterior precisa
    // desligar o especular para valer.
    const Lighting<float> luz = default_lighting<float>();  // shininess 16

    const auto plano   = render<Cfg<FlatShader<float>>>(kCube, luz, kH, 5.0f);
    const auto gouraud = render<Cfg<GouraudShader<float>>>(kCube, luz, kH, 5.0f);

    const test::ImageDiff d = test::compare(plano.data(), gouraud.data(), kW, kH);
    CAPTURE(d.percent());
    CHECK_FALSE(d.identical());
}

TEST_CASE("na esfera, o plano faceta e Gouraud não") {
    const Lighting<float> luz = default_lighting<float>();

    const auto plano   = render<Cfg<FlatShader<float>>>(kSphere, luz, kH, 4.5f);
    const auto gouraud = render<Cfg<GouraudShader<float>>>(kSphere, luz, kH, 4.5f);

    test::dump_failure("esfera_flat.ppm", plano.data(), kW, kH);
    test::dump_failure("esfera_gouraud.ppm", gouraud.data(), kW, kH);

    const VarCor vp = variacao(plano, 32);
    const VarCor vg = variacao(gouraud, 32);
    CAPTURE(vp.saltos);
    CAPTURE(vg.saltos);
    CAPTURE(vp.identicos);
    CAPTURE(vg.identicos);
    CAPTURE(vp.maior);
    CAPTURE(vg.maior);

    REQUIRE(vp.pares > 5000);  // a esfera precisa realmente ocupar a tela

    // O portão da F5, medido e não observado.
    //
    // Gouraud reduz os saltos grandes em cerca de 10x (4,0% -> 0,4% dos pares) e
    // o salto máximo em mais da metade (241 -> 99). Ao mesmo tempo REDUZ a
    // fração de vizinhos idênticos, porque o gradiente varia continuamente. Os
    // dois critérios juntos distinguem "suave" de "constante por partes"; um
    // sozinho seria satisfeito por uma imagem chapada.
    CHECK(vg.saltos * 4 < vp.saltos);
    CHECK(vg.maior < vp.maior / 2);
    CHECK(vg.identicos < vp.identicos);

    // E as imagens são substancialmente diferentes.
    CHECK(test::compare(plano.data(), gouraud.data(), kW, kH).percent() > 5.0);
}

TEST_CASE("o sombreamento não depende do fatiamento nem do rasterizador") {
    const Lighting<float> luz = default_lighting<float>();
    const auto ref = render<Cfg<GouraudShader<float>>>(kSphere, luz, kH, 4.5f);

    for (std::int16_t bh : {std::int16_t(120), std::int16_t(40), std::int16_t(17)}) {
        CAPTURE(bh);
        REQUIRE(test::compare(ref.data(),
                              render<Cfg<GouraudShader<float>>>(kSphere, luz, bh, 4.5f).data(),
                              kW, kH)
                    .identical());
    }

    REQUIRE(test::compare(
                ref.data(),
                render<Cfg<GouraudShader<float>, ScanlineRaster>>(kSphere, luz, kH, 4.5f).data(),
                kW, kH)
                .identical());
}

TEST_CASE("a esfera bate com a referência em disco") {
    const Lighting<float> luz = default_lighting<float>();
    const auto            got = render<Cfg<GouraudShader<float>>>(kSphere, luz, kH, 4.5f);
    const std::string     ref = test::golden_path("esfera_gouraud_320x240.ppm");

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
    if (!d.identical()) test::dump_failure("esfera_got.ppm", got.data(), kW, kH);
    CHECK(d.identical());
}

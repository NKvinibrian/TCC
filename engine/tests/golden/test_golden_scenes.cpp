// Testes das quatro cenas-teste do experimento (documento, §4.6).
//
// O que estes testes protegem é a VALIDADE DA CAMPANHA, não só o desenho: as 32
// configurações vão ser medidas sobre estas malhas e esta trajetória de câmera,
// e qualquer mudança acidental em qualquer das duas invalida a comparação entre
// medições feitas antes e depois. Daí as referências em disco.
//
// Há também uma verificação que vale por si: a ORIENTAÇÃO das faces do bule. A
// malha vem de um conversor (tools/teapot2obj.py) e o sentido dos triângulos
// depende de uma convenção do dado original. Com o sentido invertido a engine
// não quebra — ela desenha o INTERIOR do bule, silenciosamente, e o backface
// culling passa a descartar exatamente as faces erradas. O teste abaixo fecha
// essa porta: numa superfície fechada, ligar o culling não pode mudar a imagem.
#include <doctest.h>

#include <string>
#include <vector>

#include "e3d/core/band_renderer.hpp"
#include "e3d/math/fixed.hpp"
#include "e3d/pipeline/renderer.hpp"
#include "e3d/raster/edge_function.hpp"
#include "e3d/scenes/registry.hpp"
#include "e3d/shade/gouraud.hpp"
#include "e3d/shade/light.hpp"
#include "e3d/visibility/paint_order.hpp"
#include "e3d/visibility/z_buffer.hpp"
#include "headless/headless_display.hpp"
#include "headless/ppm.hpp"
#include "support/image.hpp"

using namespace e3d;

namespace {

constexpr std::int16_t kW     = 320;
constexpr std::int16_t kH     = 240;
constexpr int          kFrame = 40;
constexpr Color        kFundo = rgb(12, 14, 20);

template <class Esc, class Vis, bool kCull>
struct Cfg {
    using Scalar     = Esc;
    using Raster     = EdgeFunctionRaster;
    using Visibility = Vis;
    using Shader     = GouraudShader<Esc>;
    static constexpr bool kBackfaceCull = kCull;
};

// Um quadro completo da cena, em quadro inteiro (banda = altura da tela). A
// invariância em relação à altura da banda já é testada em test_band_renderer.
template <class C>
std::vector<Color> render(scenes::Id id, RenderStats& stats, int frame = kFrame) {
    using S = typename C::Scalar;
    using T = ScalarTraits<S>;

    const MeshView<S> mesh = scenes::mesh_of<S>(id);
    const Camera<S>   cam =
        scenes::camera_of<S>(id, frame, T::from_float(static_cast<float>(kW) / kH));

    headless::HeadlessDisplay    disp(kW, kH);
    std::vector<Color>           band(static_cast<std::size_t>(kW) * kH);
    std::vector<CameraVertex<S>> verts(mesh.vertex_count);
    std::vector<S>               inten(mesh.vertex_count);
    std::vector<ScreenTri<S>>    tris(static_cast<std::size_t>(mesh.triangle_count) *
                                   kMaxTrisPerInput);
    std::vector<Depth>           depth(static_cast<std::size_t>(kW) * kH);

    typename Renderer<C>::Buffers b;
    b.vertices     = verts.data();
    b.triangles    = tris.data();
    b.tri_capacity = static_cast<int>(tris.size());
    b.depth        = depth.data();
    b.intensity    = inten.data();

    Renderer<C> r(b);
    stats.reset();
    r.begin_frame(mesh, cam.view() * scenes::model_of<S>(id, frame), cam.projection(), kW, kH,
                  default_lighting<S>(), stats);
    render_banded(disp, band.data(), kH, [&](Framebuffer& fb) {
        fb.clear(kFundo);
        r.draw_band(fb, stats, [id](typename C::Shader& sh, const ScreenTri<S>& st) {
            sh.base = scenes::color_of<S>(id, st.face);
        });
    });
    return std::vector<Color>(disp.pixels(), disp.pixels() + disp.pixel_count());
}

int cobertos(const std::vector<Color>& img) {
    int n = 0;
    for (Color c : img) n += (c != kFundo);
    return n;
}

using Padrao = Cfg<float, ZBuffer, true>;

struct CenaInfo {
    scenes::Id  id;
    const char* golden;
    int         triangulos;
};

const CenaInfo kCenas[4] = {
    {scenes::Id::kCubo, "cena_cubo_320x240_f40.ppm", 12},
    {scenes::Id::kEsfera, "cena_esfera_320x240_f40.ppm", 396},
    {scenes::Id::kModelo, "cena_modelo_320x240_f40.ppm", 992},
    {scenes::Id::kComposta, "cena_composta_320x240_f40.ppm", 48},
};

}  // namespace

TEST_CASE("as quatro cenas têm a contagem de triângulos que o documento prevê") {
    // §4.6: 12, ~400, ~1.000 e múltiplos objetos. Os valores exatos entram aqui
    // porque são os números que vão para o Capítulo 5.
    for (const CenaInfo& c : kCenas) {
        CAPTURE(std::string(scenes::name_of(c.id)));
        CHECK(scenes::mesh_of<float>(c.id).triangle_count == c.triangulos);
        CHECK(scenes::mesh_of<fx16>(c.id).triangle_count == c.triangulos);
    }
    // A cena-modelo precisa mesmo estar na ordem de mil triângulos.
    CHECK(scenes::Scene<float, scenes::Id::kModelo>::kTriangles > 900);
    CHECK(scenes::Scene<float, scenes::Id::kModelo>::kTriangles < 1100);
}

TEST_CASE("cada cena bate com a referência em disco") {
    for (const CenaInfo& c : kCenas) {
        CAPTURE(std::string(scenes::name_of(c.id)));
        RenderStats              st;
        const std::vector<Color> got = render<Padrao>(c.id, st);

        const std::string  ref = test::golden_path(c.golden);
        std::vector<Color> esperado;
        int                ew = 0, eh = 0;
        if (!headless::load_ppm(ref.c_str(), esperado, ew, eh)) {
            headless::save_ppm(ref.c_str(), got.data(), kW, kH);
            FAIL("referência ausente; gerada em " << ref << " — inspecione e rode de novo");
        }
        REQUIRE(ew == kW);
        REQUIRE(eh == kH);

        const test::ImageDiff d = test::compare(esperado.data(), got.data(), kW, kH);
        CAPTURE(d.differing);
        if (!d.identical()) test::dump_failure(c.golden, got.data(), kW, kH);
        CHECK(d.identical());
    }
}

TEST_CASE("todas as cenas ocupam uma fração comparável da tela") {
    // Não é preciosismo estético: se uma cena preenchesse 4% e outra 15%, o
    // tempo de rasterização das duas não seria comparável, e a diferença entre
    // cenas se confundiria com a diferença entre configurações. Foi exatamente
    // o que aconteceu na primeira versão da cena-modelo (4,2%), corrigida
    // aproximando a câmera.
    for (const CenaInfo& c : kCenas) {
        CAPTURE(std::string(scenes::name_of(c.id)));
        RenderStats st;
        const double frac = 100.0 * cobertos(render<Padrao>(c.id, st)) / (kW * kH);
        CAPTURE(frac);
        CHECK(frac > 8.0);
        CHECK(frac < 20.0);
    }
}

TEST_CASE("o backface culling descarta cerca de metade e não altera a imagem") {
    // A PROPRIEDADE: numa superfície fechada e opaca, toda face de trás está
    // atrás de alguma face da frente no mesmo pixel. Com z-buffer, portanto,
    // ligar ou desligar o culling só muda o TEMPO, nunca o resultado.
    //
    // É o que valida a orientação da malha convertida. Com o sentido invertido,
    // o culling descartaria as faces da frente e as duas imagens divergiriam em
    // quase toda a silhueta, não em 0,02% dela.
    for (const CenaInfo& c : kCenas) {
        CAPTURE(std::string(scenes::name_of(c.id)));
        RenderStats st_com, st_sem;
        const std::vector<Color> com = render<Cfg<float, ZBuffer, true>>(c.id, st_com);
        const std::vector<Color> sem = render<Cfg<float, ZBuffer, false>>(c.id, st_sem);

        const double frac_culled =
            100.0 * st_com.geometry.culled / st_com.geometry.submitted;
        CAPTURE(frac_culled);
        CHECK(frac_culled > 40.0);
        CHECK(frac_culled < 70.0);
        CHECK(st_sem.geometry.culled == 0);

        // O bule tem aberturas reais — a ponta do bico e a junção da tampa —
        // por onde alguns pixels de face interna aparecem legitimamente. Daí a
        // tolerância não ser zero; ela é, medida, 17 pixels em 76.800.
        const test::ImageDiff d = test::compare(com.data(), sem.data(), kW, kH);
        CAPTURE(d.differing);
        CHECK(d.percent() < 0.1);
    }
}

TEST_CASE("a divergência do algoritmo do pintor é quantificada por cena") {
    // Números para o Capítulo 5, não apenas um teste. O z-buffer é a referência
    // de correção (§2.2.2); a diferença é o erro do pintor naquela cena.
    //
    // Medido em 76.800 pixels, no quadro 40:
    //   cubo       0 px          convexo, ordenação por centróide sempre correta
    //   esfera     0 px          idem
    //   modelo    69 px (0,09%)  alça e bico passando sobre o bojo
    //   composta 181 px (0,24%)  objetos separados, ordem sensível à disposição
    struct Esperado { scenes::Id id; double teto; };
    const Esperado kTeto[4] = {{scenes::Id::kCubo, 0.001},
                               {scenes::Id::kEsfera, 0.001},
                               {scenes::Id::kModelo, 0.5},
                               {scenes::Id::kComposta, 0.5}};

    for (const Esperado& e : kTeto) {
        CAPTURE(std::string(scenes::name_of(e.id)));
        RenderStats st_z, st_p;
        const std::vector<Color> z = render<Cfg<float, ZBuffer, true>>(e.id, st_z);
        const std::vector<Color> p = render<Cfg<float, PaintOrder, true>>(e.id, st_p);

        const test::ImageDiff d = test::compare(z.data(), p.data(), kW, kH);
        CAPTURE(d.differing);
        CAPTURE(d.percent());
        CHECK(d.percent() <= e.teto);
        // Os dois desenham o mesmo número de triângulos: o pintor erra a ORDEM,
        // nunca o conjunto.
        CHECK(st_z.rasterized == st_p.rasterized);
    }
}

TEST_CASE("a cena-modelo renderiza também em Q16.16") {
    // A malha do bule nasce de literais float e é convertida em tempo de
    // compilação. Este teste confirma que a conversão não estourou a faixa do
    // Q16.16 (posições em [-1, 1], normais unitárias) e que a imagem resultante
    // é a mesma cena, não um amontoado.
    RenderStats st_f, st_x;
    const std::vector<Color> f = render<Cfg<float, ZBuffer, true>>(scenes::Id::kModelo, st_f);
    const std::vector<Color> x = render<Cfg<fx16, ZBuffer, true>>(scenes::Id::kModelo, st_x);

    CHECK(st_x.geometry.submitted == st_f.geometry.submitted);
    // Mesma ordem de grandeza de faces sobreviventes: o culling em ponto fixo
    // decide pelo sinal de uma área, e sinais trocados apareceriam aqui.
    CHECK(st_x.geometry.culled == doctest::Approx(st_f.geometry.culled).epsilon(0.05));

    const int cf = cobertos(f), cx = cobertos(x);
    CAPTURE(cf);
    CAPTURE(cx);
    CHECK(cx == doctest::Approx(cf).epsilon(0.02));  // mesma silhueta a 2%

    // A divergência de pixels entre as duas aritméticas é a métrica de qualidade
    // visual proposta para o Capítulo 5. Aqui ela é apenas registrada e limitada.
    const test::ImageDiff d = test::compare(f.data(), x.data(), kW, kH);
    CAPTURE(d.percent());
    CAPTURE(d.worst_delta);
    CHECK(d.percent() < 8.0);
}

#include <doctest.h>

#include <cmath>

#include "e3d/core/camera.hpp"
#include "e3d/dev/shapes.hpp"
#include "e3d/pipeline/clip.hpp"
#include "e3d/pipeline/cull.hpp"
#include "e3d/pipeline/geometry.hpp"

using namespace e3d;
using V3 = Vec3<float>;
using V4 = Vec4<float>;
using M4 = Mat4<float>;
using CV = ClipVertex<float>;

// Intensidade neutra: estes testes exercitam geometria, não iluminação.
static const float kLuz[3] = {1.0f, 1.0f, 1.0f};

// ===========================================================================
// Backface culling
// ===========================================================================

TEST_CASE("a normal da face sai da ordem dos vértices") {
    // Anti-horário visto de +Z produz normal em +Z.
    const V3 n = face_normal(V3{0, 0, 0}, V3{1, 0, 0}, V3{0, 1, 0});
    CHECK(n.z > 0.0f);
    CHECK(n.x == doctest::Approx(0.0f));
    CHECK(n.y == doctest::Approx(0.0f));

    // Inverter dois vértices inverte a normal — é assim que a orientação da
    // face fica codificada na própria ordem dos índices.
    const V3 inv = face_normal(V3{0, 0, 0}, V3{0, 1, 0}, V3{1, 0, 0});
    CHECK(inv.z < 0.0f);
}

TEST_CASE("o critério N·V do documento separa frente de verso") {
    // Espaço de câmera: observador na origem olhando ao longo de -Z.
    // Triângulo a 5 unidades à frente, anti-horário visto da câmera.
    const V3 a{0, 0, -5}, b{1, 0, -5}, c{0, 1, -5};
    CHECK_FALSE(is_backface(a, b, c));

    // Mesmo triângulo com a ordem invertida: agora é face traseira.
    CHECK(is_backface(a, c, b));
}

namespace {
// Conta triângulos de costas para uma dada posição de câmera.
int count_backfaces(const MeshView<float>& mesh, const V3& eye) {
    Camera<float> cam;
    cam.eye    = eye;
    cam.center = {0, 0, 0};
    cam.up     = {0, 1, 0};

    CameraVertex<float> scratch[24];
    transform_vertices(mesh, cam.view(), scratch);

    int back = 0;
    for (std::uint16_t t = 0; t < mesh.triangle_count; ++t)
        if (is_backface(scratch[mesh.index(t, 0)].pos, scratch[mesh.index(t, 1)].pos,
                        scratch[mesh.index(t, 2)].pos))
            ++back;
    return back;
}
}  // namespace

TEST_CASE("de uma direção genérica, o cubo mostra três das seis faces") {
    // Câmera fora dos três planos coordenados: vê exatamente as faces +X, +Y e
    // +Z. É o caso em que o culling remove metade — o número que o documento
    // (§2.7.3) usa como expectativa a ser medida.
    constexpr auto        cube = dev::make_cube<float>(1.0f);
    const MeshView<float> mesh = dev::view_of(cube);
    CHECK(count_backfaces(mesh, V3{5, 4, 6}) == 6);
    CHECK(count_backfaces(mesh, V3{-5, -4, -6}) == 6);
}

TEST_CASE("visto de frente, o cubo mostra uma face só") {
    // Com a câmera sobre o eixo Z, as quatro faces laterais ficam exatamente de
    // perfil e são descartadas, corretamente: o plano de cada uma não separa a
    // câmera do lado externo. Sobra apenas a face da frente.
    //
    // O caso é registrado porque contraria a leitura ingênua de "o culling
    // remove metade": metade é o comportamento típico de uma direção genérica,
    // não uma identidade. Para um cubo o número de faces visíveis é 1, 2 ou 3
    // conforme o alinhamento.
    constexpr auto        cube = dev::make_cube<float>(1.0f);
    const MeshView<float> mesh = dev::view_of(cube);
    CHECK(count_backfaces(mesh, V3{0, 0, 6}) == 10);   // só +Z visível
    CHECK(count_backfaces(mesh, V3{0, 2.5f, 6}) == 8);  // +Z e +Y
}

TEST_CASE("de qualquer ângulo, um sólido convexo nunca mostra mais que metade") {
    // A propriedade que realmente vale sempre para um poliedro convexo fechado.
    constexpr auto        cube = dev::make_cube<float>(1.0f);
    const MeshView<float> mesh = dev::view_of(cube);

    for (int i = 0; i < 65536; i += 1237) {
        const Angle ang = static_cast<Angle>(i);
        const int   back =
            count_backfaces(mesh, V3{6.0f * e3d::sin<float>(ang), 2.5f,
                                     6.0f * e3d::cos<float>(ang)});
        CAPTURE(i);
        REQUIRE(back >= 6);   // no máximo metade visível
        REQUIRE(back <= 12);
    }
}

// ===========================================================================
// Recorte no plano near
// ===========================================================================

namespace {
// Constrói um vértice de clip space a partir de z e w diretos, para exercitar o
// recorte sem depender da matriz de projeção.
CV cv(float x, float y, float z, float w) {
    return CV{{x, y, z, w}, 1.0f};
}
}  // namespace

TEST_CASE("triângulo inteiramente à frente do near passa intacto") {
    const CV in[3] = {cv(0, 0, 0, 5), cv(1, 0, 0, 5), cv(0, 1, 0, 5)};
    CV       out[4];
    CHECK(clip_near(in, out) == 3);
    CHECK(out[0].pos.w == doctest::Approx(5.0f));
}

TEST_CASE("triângulo inteiramente atrás do near é descartado") {
    // z + w < 0 nos três vértices.
    const CV in[3] = {cv(0, 0, -10, 1), cv(1, 0, -10, 1), cv(0, 1, -10, 1)};
    CV       out[4];
    CHECK(clip_near(in, out) == 0);
}

TEST_CASE("um vértice fora produz um quadrilátero") {
    const CV in[3] = {cv(0, 0, 0, 5),      // dentro
                      cv(1, 0, 0, 5),      // dentro
                      cv(0, 1, -10, 1)};   // fora
    CV       out[4];
    CHECK(clip_near(in, out) == 4);
    for (int i = 0; i < 4; ++i) REQUIRE(near_distance(out[i]) >= -1e-5f);
}

TEST_CASE("dois vértices fora produzem um triângulo menor") {
    const CV in[3] = {cv(0, 0, 0, 5),      // dentro
                      cv(1, 0, -10, 1),    // fora
                      cv(0, 1, -10, 1)};   // fora
    CV       out[4];
    CHECK(clip_near(in, out) == 3);
    for (int i = 0; i < 3; ++i) REQUIRE(near_distance(out[i]) >= -1e-5f);
}

TEST_CASE("os vértices criados ficam exatamente sobre o plano") {
    // O ponto do recorte é este: se o vértice novo cair fora, mesmo por pouco, a
    // divisão perspectiva pode produzir w próximo de zero e jogar o triângulo
    // para o outro lado da tela.
    const CV in[3] = {cv(0, 0, 4, 5), cv(2, 0, 4, 5), cv(1, 3, -8, 2)};
    CV       out[4];
    const int n = clip_near(in, out);
    REQUIRE(n == 4);

    int sobre_o_plano = 0;
    for (int i = 0; i < n; ++i)
        if (std::fabs(near_distance(out[i])) < 1e-4f) ++sobre_o_plano;
    CHECK(sobre_o_plano == 2);  // as duas arestas cortadas
}

TEST_CASE("o recorte interpola os atributos junto") {
    // Intensidades diferentes nas pontas: o vértice criado precisa receber a
    // intensidade interpolada, senão o sombreamento de Gouraud (F5) mostraria
    // uma descontinuidade na aresta de corte — justamente onde o recorte agiu.
    CV in[3] = {cv(0, 0, 4, 5), cv(1, 0, 4, 5), cv(0, 1, -8, 2)};
    in[0].intensity = 1.0f;
    in[1].intensity = 1.0f;
    in[2].intensity = 0.0f;

    CV        out[4];
    const int n = clip_near(in, out);
    REQUIRE(n == 4);

    // Algum vértice de saída precisa ter intensidade estritamente entre as duas
    // das pontas: 1.0 puro ou 0.0 puro em todos significaria atributo copiado,
    // não interpolado.
    bool misturada = false;
    for (int i = 0; i < n; ++i)
        if (out[i].intensity > 0.01f && out[i].intensity < 0.99f) misturada = true;
    CHECK(misturada);
}

// ===========================================================================
// Estágio completo
// ===========================================================================

TEST_CASE("o estágio de vértices transforma cada vértice uma só vez") {
    constexpr auto        cube = dev::make_cube<float>(1.0f);
    const MeshView<float> mesh = dev::view_of(cube);
    CHECK(mesh.vertex_count == 24);
    CHECK(mesh.triangle_count == 12);

    CameraVertex<float> scratch[24];
    transform_vertices(mesh, translation<float>(0, 0, -10), scratch);

    // 24 vértices para 12 triângulos: sem indexação seriam 36 transformações.
    for (int i = 0; i < 24; ++i) REQUIRE(scratch[i].pos.z < -8.0f);
    // Normais são direções: a translação não as move.
    CHECK(length(scratch[0].normal) == doctest::Approx(1.0f));
}

TEST_CASE("cubo à frente da câmera: metade dos triângulos é descartada") {
    constexpr auto        cube = dev::make_cube<float>(1.0f);
    const MeshView<float> mesh = dev::view_of(cube);

    // Direção genérica, para que as três faces visíveis não fiquem de perfil.
    Camera<float> cam;
    cam.eye    = {5, 4, 6};
    cam.center = {0, 0, 0};
    cam.up     = {0, 1, 0};
    cam.aspect = 4.0f / 3.0f;
    cam.z_near = 0.5f;
    cam.z_far  = 50.0f;

    CameraVertex<float> scratch[24];
    transform_vertices(mesh, cam.view(), scratch);

    const M4 proj = cam.projection();

    SUBCASE("com culling") {
        GeometryStats stats;
        ScreenTri<float> out[kMaxTrisPerInput];
        for (std::uint16_t t = 0; t < mesh.triangle_count; ++t)
            process_triangle<float, true>(scratch[mesh.index(t, 0)], scratch[mesh.index(t, 1)],
                                          scratch[mesh.index(t, 2)], kLuz, proj, 320, 240, out,
                                          stats);
        CHECK(stats.submitted == 12);
        CHECK(stats.culled == 6);
        CHECK(stats.clipped == 0);
        CHECK(stats.emitted == 6);
    }

    SUBCASE("sem culling nada é descartado") {
        GeometryStats stats;
        ScreenTri<float> out[kMaxTrisPerInput];
        for (std::uint16_t t = 0; t < mesh.triangle_count; ++t)
            process_triangle<float, false>(scratch[mesh.index(t, 0)], scratch[mesh.index(t, 1)],
                                           scratch[mesh.index(t, 2)], kLuz, proj, 320, 240, out,
                                           stats);
        CHECK(stats.submitted == 12);
        CHECK(stats.culled == 0);
        CHECK(stats.emitted == 12);
    }
}

TEST_CASE("a câmera dentro do cubo não gera coordenadas absurdas") {
    // O caso que o recorte no near existe para resolver. Com a câmera dentro do
    // cubo há faces atrás dela: sem recorte, a divisão por um w negativo joga o
    // triângulo espelhado para o outro lado da tela, e nenhum teste posterior
    // consegue distinguir isso de geometria legítima.
    constexpr auto        cube = dev::make_cube<float>(2.0f);
    const MeshView<float> mesh = dev::view_of(cube);

    Camera<float> cam;
    cam.eye    = {0, 0, 0};  // no centro do cubo
    cam.center = {0, 0, -1};
    cam.up     = {0, 1, 0};
    cam.aspect = 4.0f / 3.0f;
    cam.z_near = 0.5f;
    cam.z_far  = 50.0f;

    CameraVertex<float> scratch[24];
    transform_vertices(mesh, cam.view(), scratch);
    const M4 proj = cam.projection();

    GeometryStats    stats;
    ScreenTri<float> out[kMaxTrisPerInput];
    for (std::uint16_t t = 0; t < mesh.triangle_count; ++t) {
        const int n =
            process_triangle<float, false>(scratch[mesh.index(t, 0)], scratch[mesh.index(t, 1)],
                                           scratch[mesh.index(t, 2)], kLuz, proj, 320, 240, out,
                                           stats);
        for (int i = 0; i < n; ++i)
            for (int k = 0; k < 3; ++k) {
                REQUIRE(std::isfinite(out[i].pos[k].x));
                REQUIRE(std::isfinite(out[i].pos[k].y));
                // Todo vértice sobrevivente está à frente do near, logo o w era
                // positivo e o NDC ficou dentro da faixa válida em profundidade.
                // Um w negativo, que é o que o recorte existe para eliminar,
                // apareceria aqui como z fora de [-1, 1].
                REQUIRE(out[i].pos[k].z >= -1.001f);
                REQUIRE(out[i].pos[k].z <= 1.001f);
            }
    }
    // Algumas faces estavam atrás: parte foi recortada, parte sobreviveu.
    CHECK(stats.clipped > 0);
    CHECK(stats.emitted > 0);
}

TEST_CASE("um triângulo cortado pelo near pode virar dois") {
    // Quadrilátero recortado -> leque de dois triângulos. Se process_triangle
    // devolvesse só um, um pedaço da geometria sumiria da tela.
    Camera<float> cam;
    cam.eye    = {0, 0, 0};
    cam.center = {0, 0, -1};
    cam.up     = {0, 1, 0};
    cam.aspect = 1.0f;
    cam.z_near = 1.0f;
    cam.z_far  = 50.0f;

    // Dois vértices à frente do near, um atrás.
    const CameraVertex<float> a{{-1, -1, -5}, {0, 0, 1}};
    const CameraVertex<float> b{{1, -1, -5}, {0, 0, 1}};
    const CameraVertex<float> c{{0, 1, 0.5f}, {0, 0, 1}};  // atrás da câmera

    GeometryStats    stats;
    ScreenTri<float> out[kMaxTrisPerInput];
    const int        n =
        process_triangle<float, false>(a, b, c, kLuz, cam.projection(), 320, 240, out, stats);
    CHECK(n == 2);
    CHECK(stats.emitted == 2);
}

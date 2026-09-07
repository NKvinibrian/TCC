#include <doctest.h>

#include <cmath>

#include "e3d/core/camera.hpp"
#include "e3d/math/mat.hpp"
#include "e3d/math/transform.hpp"

using namespace e3d;
using V3 = Vec3<float>;
using V4 = Vec4<float>;
using M4 = Mat4<float>;

namespace {

// A tabela trigonométrica tem passo de 4096 posições na volta, então matrizes de
// rotação carregam ~1e-4 de erro. Comparações envolvendo rotação usam esta
// tolerância; as que não envolvem exigem igualdade bem mais apertada.
constexpr float kRotTol = 2e-4f;

bool mat_approx(const M4& a, const M4& b, float tol) {
    for (int i = 0; i < 16; ++i)
        if (std::fabs(a.m[i] - b.m[i]) > tol) return false;
    return true;
}

}  // namespace

TEST_CASE("identidade e multiplicação neutra") {
    const M4 id = mat4_identity<float>();
    CHECK(id(0, 0) == 1.0f);
    CHECK(id(0, 1) == 0.0f);
    CHECK(id(3, 3) == 1.0f);

    const M4 t = translation<float>(1.0f, 2.0f, 3.0f);
    CHECK(mat_approx(t * id, t, 1e-6f));
    CHECK(mat_approx(id * t, t, 1e-6f));
}

TEST_CASE("armazenamento row-major põe a translação na quarta coluna") {
    // Confere o layout contra a eq. 4 do documento: se estivesse column-major,
    // tx cairia em m[12] e todas as equações do texto ficariam transpostas.
    const M4 t = translation<float>(7.0f, 8.0f, 9.0f);
    CHECK(t(0, 3) == 7.0f);
    CHECK(t(1, 3) == 8.0f);
    CHECK(t(2, 3) == 9.0f);
    CHECK(t.m[3] == 7.0f);
}

TEST_CASE("translação move pontos e não move direções") {
    const M4 t = translation<float>(10.0f, 0.0f, -5.0f);

    const V4 p = transform_point(t, V3{1, 2, 3});
    CHECK(p.x == doctest::Approx(11.0f));
    CHECK(p.y == doctest::Approx(2.0f));
    CHECK(p.z == doctest::Approx(-2.0f));
    CHECK(p.w == doctest::Approx(1.0f));

    // Direções têm w = 0 e são imunes à translação — é o que mantém as normais
    // corretas depois da transformação de modelo.
    const V3 d = transform_dir(t, V3{1, 2, 3});
    CHECK(d == V3{1, 2, 3});
}

TEST_CASE("escala") {
    const M4 s = scaling<float>(2.0f, 3.0f, 4.0f);
    const V4 p = transform_point(s, V3{1, 1, 1});
    CHECK(p.x == doctest::Approx(2.0f));
    CHECK(p.y == doctest::Approx(3.0f));
    CHECK(p.z == doctest::Approx(4.0f));
}

TEST_CASE("rotações de 90 graus levam os eixos onde devem") {
    const V3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};

    // Rz(90): X -> Y
    const V3 rz = transform_dir(rotation_z<float>(kAngle90), x);
    CHECK(rz.x == doctest::Approx(0.0f).epsilon(kRotTol));
    CHECK(rz.y == doctest::Approx(1.0f).epsilon(kRotTol));

    // Rx(90): Y -> Z
    const V3 rx = transform_dir(rotation_x<float>(kAngle90), y);
    CHECK(rx.y == doctest::Approx(0.0f).epsilon(kRotTol));
    CHECK(rx.z == doctest::Approx(1.0f).epsilon(kRotTol));

    // Ry(90): Z -> X
    const V3 ry = transform_dir(rotation_y<float>(kAngle90), z);
    CHECK(ry.z == doctest::Approx(0.0f).epsilon(kRotTol));
    CHECK(ry.x == doctest::Approx(1.0f).epsilon(kRotTol));
}

TEST_CASE("rotação preserva comprimento") {
    const V3 v{1.0f, -2.0f, 3.0f};
    const float len = length(v);
    for (int i = 0; i < 65536; i += 997) {
        const Angle a = static_cast<Angle>(i);
        REQUIRE(length(transform_dir(rotation_x<float>(a), v)) ==
                doctest::Approx(len).epsilon(1e-3));
        REQUIRE(length(transform_dir(rotation_y<float>(a), v)) ==
                doctest::Approx(len).epsilon(1e-3));
        REQUIRE(length(transform_dir(rotation_z<float>(a), v)) ==
                doctest::Approx(len).epsilon(1e-3));
    }
}

TEST_CASE("inversas por construção: R(-a) desfaz R(a)") {
    // A engine nunca inverte uma matriz numericamente — a matriz de visão já é
    // construída como inversa. Por isso o teste de inversibilidade é feito
    // compondo a transformação oposta, e não implementando um inversor que
    // ninguém usaria.
    const M4 id = mat4_identity<float>();
    for (int i = 0; i < 65536; i += 4099) {
        const Angle a   = static_cast<Angle>(i);
        const Angle neg = static_cast<Angle>(-a);
        REQUIRE(mat_approx(rotation_x<float>(a) * rotation_x<float>(neg), id, 1e-3f));
        REQUIRE(mat_approx(rotation_y<float>(a) * rotation_y<float>(neg), id, 1e-3f));
        REQUIRE(mat_approx(rotation_z<float>(a) * rotation_z<float>(neg), id, 1e-3f));
    }

    const M4 t = translation<float>(3.0f, -4.0f, 5.0f);
    CHECK(mat_approx(t * translation<float>(-3.0f, 4.0f, -5.0f), id, 1e-6f));
}

TEST_CASE("a ordem da composição importa") {
    // Transladar e depois girar não é girar e depois transladar. O teste existe
    // para travar a ordem escolhida na eq. 9, não só para constatar o óbvio.
    const M4 t  = translation<float>(10.0f, 0.0f, 0.0f);
    const M4 r  = rotation_z<float>(kAngle90);
    const V3 tr = xyz(transform_point(t * r, V3{1, 0, 0}));  // gira, depois translada
    const V3 rt = xyz(transform_point(r * t, V3{1, 0, 0}));  // translada, depois gira

    CHECK(tr.x == doctest::Approx(10.0f).epsilon(kRotTol));
    CHECK(tr.y == doctest::Approx(1.0f).epsilon(kRotTol));
    CHECK(rt.x == doctest::Approx(0.0f).epsilon(kRotTol));
    CHECK(rt.y == doctest::Approx(11.0f).epsilon(kRotTol));
}

TEST_CASE("model_matrix aplica escala, rotação e translação nessa ordem") {
    const M4 m = model_matrix<float>({10.0f, 0.0f, 0.0f}, 0, 0, kAngle90, {2.0f, 2.0f, 2.0f});
    // (1,0,0) -> escala (2,0,0) -> Rz90 (0,2,0) -> translada (10,2,0)
    const V3 p = xyz(transform_point(m, V3{1, 0, 0}));
    CHECK(p.x == doctest::Approx(10.0f).epsilon(kRotTol));
    CHECK(p.y == doctest::Approx(2.0f).epsilon(kRotTol));
}

// ---------------------------------------------------------------------------
TEST_CASE("look_at leva a câmera para a origem e o alvo para o eixo -Z") {
    const V3 eye{0, 0, 5}, center{0, 0, 0}, up{0, 1, 0};
    const M4 v = look_at(eye, center, up);

    const V3 e = xyz(transform_point(v, eye));
    CHECK(e.x == doctest::Approx(0.0f).epsilon(1e-5));
    CHECK(e.y == doctest::Approx(0.0f).epsilon(1e-5));
    CHECK(e.z == doctest::Approx(0.0f).epsilon(1e-5));

    const V3 c = xyz(transform_point(v, center));
    CHECK(c.x == doctest::Approx(0.0f).epsilon(1e-5));
    CHECK(c.y == doctest::Approx(0.0f).epsilon(1e-5));
    CHECK(c.z == doctest::Approx(-5.0f));  // à frente da câmera, ao longo de -Z
}

TEST_CASE("look_at produz base ortonormal para posições arbitrárias") {
    const V3 eye{3.0f, 4.0f, -2.0f}, center{-1.0f, 0.5f, 1.0f}, up{0, 1, 0};
    const M4 m = look_at(eye, center, up);

    const V3 u{m(0, 0), m(0, 1), m(0, 2)};
    const V3 v{m(1, 0), m(1, 1), m(1, 2)};
    const V3 w{m(2, 0), m(2, 1), m(2, 2)};

    CHECK(length(u) == doctest::Approx(1.0f));
    CHECK(length(v) == doctest::Approx(1.0f));
    CHECK(length(w) == doctest::Approx(1.0f));
    CHECK(dot(u, v) == doctest::Approx(0.0f).epsilon(1e-5));
    CHECK(dot(v, w) == doctest::Approx(0.0f).epsilon(1e-5));
    CHECK(dot(u, w) == doctest::Approx(0.0f).epsilon(1e-5));

    // A câmera continua indo parar na origem.
    const V3 e = xyz(transform_point(m, eye));
    CHECK(length(e) == doctest::Approx(0.0f).epsilon(1e-4));
}

// ---------------------------------------------------------------------------
TEST_CASE("perspectiva mapeia o plano near em -1 e o far em +1") {
    const M4 p = perspective<float>(angle_from_degrees(90.0), 1.0f, 1.0f, 100.0f);

    // A câmera olha ao longo de -Z, então o plano near está em z = -near.
    const V3 near_ndc = perspective_divide(transform_point(p, V3{0, 0, -1.0f}));
    CHECK(near_ndc.z == doctest::Approx(-1.0f).epsilon(1e-4));

    const V3 far_ndc = perspective_divide(transform_point(p, V3{0, 0, -100.0f}));
    CHECK(far_ndc.z == doctest::Approx(1.0f).epsilon(1e-4));
}

TEST_CASE("com fov de 90 graus a borda da tela está a 45 graus do eixo") {
    const M4 p = perspective<float>(angle_from_degrees(90.0), 1.0f, 1.0f, 100.0f);
    // x = -z coloca o ponto exatamente na diagonal a 45 graus.
    const V3 ndc = perspective_divide(transform_point(p, V3{10.0f, 0.0f, -10.0f}));
    CHECK(ndc.x == doctest::Approx(1.0f).epsilon(1e-3));
}

TEST_CASE("perspectiva encolhe com a distância") {
    const M4 p = perspective<float>(angle_from_degrees(60.0), 1.0f, 1.0f, 100.0f);
    const V3 perto  = perspective_divide(transform_point(p, V3{1.0f, 0.0f, -2.0f}));
    const V3 longe  = perspective_divide(transform_point(p, V3{1.0f, 0.0f, -20.0f}));
    CHECK(std::fabs(longe.x) < std::fabs(perto.x));
}

TEST_CASE("aspecto não-quadrado comprime o eixo X") {
    const M4 quad = perspective<float>(angle_from_degrees(90.0), 1.0f, 1.0f, 100.0f);
    const M4 wide = perspective<float>(angle_from_degrees(90.0), 4.0f / 3.0f, 1.0f, 100.0f);
    CHECK(wide(0, 0) == doctest::Approx(quad(0, 0) * 3.0f / 4.0f));
    CHECK(wide(1, 1) == doctest::Approx(quad(1, 1)));
}

// ---------------------------------------------------------------------------
TEST_CASE("to_screen inverte o eixo Y") {
    // NDC tem +Y para cima; o framebuffer tem a linha 0 no topo. Errar isso
    // produz a cena espelhada na vertical, que é fácil de não notar num cubo.
    const V3 topo_esq = to_screen<float>({-1.0f, 1.0f, 0.0f}, 320, 240);
    CHECK(topo_esq.x == doctest::Approx(0.0f));
    CHECK(topo_esq.y == doctest::Approx(0.0f));

    const V3 base_dir = to_screen<float>({1.0f, -1.0f, 0.0f}, 320, 240);
    CHECK(base_dir.x == doctest::Approx(320.0f));
    CHECK(base_dir.y == doctest::Approx(240.0f));

    const V3 centro = to_screen<float>({0.0f, 0.0f, 0.5f}, 320, 240);
    CHECK(centro.x == doctest::Approx(160.0f));
    CHECK(centro.y == doctest::Approx(120.0f));
    CHECK(centro.z == doctest::Approx(0.5f));  // z passa intacto para o z-buffer
}

// ---------------------------------------------------------------------------
TEST_CASE("a MVP composta equivale a aplicar as três em sequência") {
    Camera<float> cam;
    cam.eye    = {0, 2, 6};
    cam.center = {0, 0, 0};
    cam.up     = {0, 1, 0};
    cam.aspect = 320.0f / 240.0f;
    cam.z_near = 0.5f;
    cam.z_far  = 50.0f;

    const M4 model = model_matrix<float>({1.0f, 0.0f, 0.0f}, 0, kAngle90 / 2, 0, {1, 1, 1});
    const V3 v{0.5f, 0.25f, -0.75f};

    const V4 passo  = cam.projection() * (cam.view() * (model * point4(v)));
    const V4 junto  = cam.mvp(model) * point4(v);

    CHECK(junto.x == doctest::Approx(passo.x).epsilon(1e-4));
    CHECK(junto.y == doctest::Approx(passo.y).epsilon(1e-4));
    CHECK(junto.z == doctest::Approx(passo.z).epsilon(1e-4));
    CHECK(junto.w == doctest::Approx(passo.w).epsilon(1e-4));
}

TEST_CASE("a câmera em órbita depende do quadro, nunca do relógio") {
    // Requisito R8: duas execuções da mesma cena precisam ver exatamente a mesma
    // trajetória, senão as 32 configurações do experimento não são comparáveis.
    const Angle passo = angle_from_degrees(1.0);
    for (int f : {0, 1, 37, 360, 5000}) {
        const Camera<float> a = orbit_camera<float>(f, 5.0f, 2.0f, passo, 1.0f);
        const Camera<float> b = orbit_camera<float>(f, 5.0f, 2.0f, passo, 1.0f);
        REQUIRE(a.eye == b.eye);
    }

    // E a órbita mantém o raio.
    const Camera<float> c = orbit_camera<float>(90, 5.0f, 0.0f, passo, 1.0f);
    CHECK(length(c.eye) == doctest::Approx(5.0f).epsilon(1e-3));
}

// ---------------------------------------------------------------------------
TEST_CASE("pipeline geométrico completo sobre um cubo") {
    // Integração de tudo: model -> view -> projeção -> divisão -> viewport, com
    // números conferíveis à mão. Cada peça já tem teste próprio; o que este
    // verifica é que elas se compõem na ordem e na convenção certas — que é onde
    // erros de sinal e de transposição realmente aparecem.
    //
    // Câmera em (0,0,5) olhando a origem, fov 90, aspecto 4:3, tela 320x240.
    // A matriz de visão vira simplesmente (x, y, z-5).
    Camera<float> cam;
    cam.eye    = {0, 0, 5};
    cam.center = {0, 0, 0};
    cam.up     = {0, 1, 0};
    cam.fov    = angle_from_degrees(90.0);
    cam.aspect = 4.0f / 3.0f;
    cam.z_near = 0.5f;
    cam.z_far  = 50.0f;

    const M4 mvp = cam.mvp(mat4_identity<float>());

    auto para_tela = [&](const V3& v) {
        return to_screen<float>(perspective_divide(transform_point(mvp, v)), 320, 240);
    };

    // Vértice superior direito da face DA FRENTE (z = +1, a 4 unidades da câmera):
    //   clip = (0,75 · 1, 1 · 1, ..., 4)  ->  ndc = (0,1875, 0,25)
    //   tela = ((0,1875+1)·160, (1-0,25)·120) = (190, 90)
    const V3 frente = para_tela({1, 1, 1});
    CHECK(frente.x == doctest::Approx(190.0f).epsilon(1e-4));
    CHECK(frente.y == doctest::Approx(90.0f).epsilon(1e-4));

    // Mesmo vértice na face DE TRÁS (z = -1, a 6 unidades): ndc = (0,125, 0,1667)
    //   tela = (180, 100)
    const V3 tras = para_tela({1, 1, -1});
    CHECK(tras.x == doctest::Approx(180.0f).epsilon(1e-4));
    CHECK(tras.y == doctest::Approx(100.0f).epsilon(1e-4));

    // A face da frente ocupa mais tela que a de trás: é a perspectiva funcionando.
    CHECK(std::fabs(frente.x - 160.0f) > std::fabs(tras.x - 160.0f));

    // O eixo Y não está espelhado: um vértice de cima fica ACIMA do centro, ou
    // seja com y de tela menor que 120.
    CHECK(para_tela({0, 1, 1}).y < 120.0f);
    CHECK(para_tela({0, -1, 1}).y > 120.0f);

    // O cubo inteiro cai dentro do volume de visão, com z em [-1, 1].
    for (float x : {-1.0f, 1.0f})
        for (float y : {-1.0f, 1.0f})
            for (float z : {-1.0f, 1.0f}) {
                const V3 s = para_tela({x, y, z});
                REQUIRE(s.z >= -1.0f);
                REQUIRE(s.z <= 1.0f);
                REQUIRE(s.x >= 0.0f);
                REQUIRE(s.x <= 320.0f);
                REQUIRE(s.y >= 0.0f);
                REQUIRE(s.y <= 240.0f);
            }
}

#include <doctest.h>

#include <cmath>

#include "e3d/math/vec.hpp"

using namespace e3d;
using V3 = Vec3<float>;

TEST_CASE("álgebra vetorial básica") {
    const V3 a{1.0f, 2.0f, 3.0f};
    const V3 b{4.0f, 5.0f, 6.0f};

    CHECK(a + b == V3{5.0f, 7.0f, 9.0f});
    CHECK(b - a == V3{3.0f, 3.0f, 3.0f});
    CHECK(-a == V3{-1.0f, -2.0f, -3.0f});
    CHECK(a * 2.0f == V3{2.0f, 4.0f, 6.0f});
    CHECK(2.0f * a == a * 2.0f);
    CHECK(mul_elem(a, b) == V3{4.0f, 10.0f, 18.0f});
}

TEST_CASE("produto escalar") {
    CHECK(dot(V3{1, 2, 3}, V3{4, 5, 6}) == doctest::Approx(32.0f));
    // Vetores ortogonais têm produto escalar nulo — é o critério que o backface
    // culling usa no limiar (documento, eq. 15).
    CHECK(dot(V3{1, 0, 0}, V3{0, 1, 0}) == doctest::Approx(0.0f));
    CHECK(dot(V3{1, 0, 0}, V3{-1, 0, 0}) == doctest::Approx(-1.0f));
}

TEST_CASE("produto vetorial segue a regra da mão direita") {
    const V3 x{1, 0, 0};
    const V3 y{0, 1, 0};
    const V3 z{0, 0, 1};

    CHECK(cross(x, y) == z);
    CHECK(cross(y, z) == x);
    CHECK(cross(z, x) == y);
    // Anticomutativo: inverter a ordem dos vértices de um triângulo inverte a
    // normal, que é exatamente como o backface culling distingue frente e verso.
    CHECK(cross(y, x) == -z);
    CHECK(cross(x, x) == V3{0, 0, 0});
}

TEST_CASE("o produto vetorial é ortogonal aos dois operandos") {
    const V3 a{1.0f, 2.0f, 3.0f};
    const V3 b{-4.0f, 5.0f, 0.5f};
    const V3 n = cross(a, b);
    CHECK(dot(n, a) == doctest::Approx(0.0f).epsilon(1e-5));
    CHECK(dot(n, b) == doctest::Approx(0.0f).epsilon(1e-5));
}

TEST_CASE("comprimento e normalização") {
    CHECK(length(V3{3, 4, 0}) == doctest::Approx(5.0f));
    CHECK(length_sq(V3{3, 4, 0}) == doctest::Approx(25.0f));

    const V3 n = normalize(V3{3, 4, 0});
    CHECK(length(n) == doctest::Approx(1.0f));
    CHECK(n.x == doctest::Approx(0.6f));
    CHECK(n.y == doctest::Approx(0.8f));
}

TEST_CASE("normalizar o vetor nulo não divide por zero") {
    // Em ponto fixo (F1b) a divisão por zero não produz NaN, produz lixo
    // silencioso que só aparece como geometria deformada na tela. O caso
    // degenerado precisa ser tratado aqui, não descoberto depois.
    const V3 n = normalize(V3{0, 0, 0});
    CHECK(n == V3{0, 0, 0});
}

TEST_CASE("ponto e direção em coordenadas homogêneas") {
    const V3 v{1, 2, 3};
    CHECK(point4(v).w == doctest::Approx(1.0f));
    CHECK(dir4(v).w == doctest::Approx(0.0f));
    CHECK(xyz(point4(v)) == v);
}

TEST_CASE("divisão perspectiva") {
    const Vec4<float> clip{2.0f, 4.0f, 6.0f, 2.0f};
    const V3          ndc = perspective_divide(clip);
    CHECK(ndc.x == doctest::Approx(1.0f));
    CHECK(ndc.y == doctest::Approx(2.0f));
    CHECK(ndc.z == doctest::Approx(3.0f));
}

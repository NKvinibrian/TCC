#include <doctest.h>

#include <cmath>

#include "e3d/math/angle.hpp"

using namespace e3d;

TEST_CASE("ângulos binários dão a volta sem fmod") {
    CHECK(angle_from_degrees(0.0) == 0);
    CHECK(angle_from_degrees(90.0) == kAngle90);
    CHECK(angle_from_degrees(180.0) == kAngle180);
    CHECK(angle_from_degrees(270.0) == kAngle270);
    // 360 graus é 65536, que trunca para 0 no uint16 — o wrap é o do próprio tipo.
    CHECK(angle_from_degrees(360.0) == 0);
    CHECK(angle_from_degrees(450.0) == kAngle90);

    // Somar ângulos nunca precisa de normalização.
    const Angle a = angle_from_degrees(300.0);
    const Angle b = angle_from_degrees(90.0);
    CHECK(static_cast<Angle>(a + b) == angle_from_degrees(30.0));
}

TEST_CASE("radianos e graus concordam") {
    CHECK(angle_from_radians(kPi) == angle_from_degrees(180.0));
    CHECK(angle_from_radians(kPi / 2.0) == angle_from_degrees(90.0));
    CHECK(angle_to_radians(kAngle180) == doctest::Approx(kPi));
}

TEST_CASE("valores conhecidos do seno") {
    CHECK(sin_q15(0) == 0);
    CHECK(sin_q15(kAngle180) == 0);
    // sin(90) é 32767 e não 32768: em Q1.15 a escala é 1/32768, então o máximo
    // representável é 0,99997. O erro de 3e-5 fica abaixo do passo da tabela.
    CHECK(sin_q15(kAngle90) == 32767);
    CHECK(sin_q15(kAngle270) == -32767);

    CHECK(cos_q15(0) == 32767);
    CHECK(cos_q15(kAngle90) == 0);
    CHECK(cos_q15(kAngle180) == -32767);
}

TEST_CASE("a tabela concorda com a libm em toda a volta") {
    // A tabela é gerada por Taylor em tempo de compilação; este teste confere o
    // resultado contra std::sin, que não é constexpr e por isso não pôde ser
    // usada na geração. Tolerância de 3 LSB de Q1.15. O erro medido é 6,2e-5, e
    // metade dele é sistemático: a tabela é escalada por 32767 e lida como
    // /32768, porque 1,0 não é representável em Q1.15. O orçamento completo está
    // no comentário da tabela em angle.hpp.
    const double tol = 3.0 / 32768.0;
    for (int i = 0; i < 65536; i += 7) {  // passo primo: varre todos os quadrantes
        const Angle  a   = static_cast<Angle>(i);
        const double ref = std::sin(angle_to_radians(a));
        const double got = static_cast<double>(sin_q15(a)) / 32768.0;
        REQUIRE(std::fabs(got - ref) < tol);
    }
}

TEST_CASE("identidade pitagórica vale em toda a volta") {
    for (int i = 0; i < 65536; i += 13) {
        const Angle  a = static_cast<Angle>(i);
        const double s = static_cast<double>(sin_q15(a)) / 32768.0;
        const double c = static_cast<double>(cos_q15(a)) / 32768.0;
        REQUIRE(std::fabs(s * s + c * c - 1.0) < 1e-3);
    }
}

TEST_CASE("simetrias do seno") {
    for (int i = 0; i < 16384; i += 61) {
        const Angle a = static_cast<Angle>(i);
        // sin(-a) == -sin(a)
        REQUIRE(sin_q15(static_cast<Angle>(-a)) == -sin_q15(a));
        // sin(180 - a) == sin(a)
        REQUIRE(sin_q15(static_cast<Angle>(kAngle180 - a)) == sin_q15(a));
    }
}

TEST_CASE("sin<float> converte a tabela sem perder valor") {
    // Qualificado: <cmath> declara um template std::sin para tipos integrais, e
    // com `using namespace e3d` os dois viram candidatos para sin<float>.
    CHECK(e3d::sin<float>(0) == doctest::Approx(0.0f));
    CHECK(e3d::sin<float>(kAngle90) == doctest::Approx(1.0f).epsilon(0.0001));
    CHECK(e3d::cos<float>(0) == doctest::Approx(1.0f).epsilon(0.0001));
    CHECK(e3d::cos<float>(kAngle180) == doctest::Approx(-1.0f).epsilon(0.0001));
}

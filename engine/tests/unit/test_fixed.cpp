#include <doctest.h>

#include <cmath>

#include "e3d/math/fixed.hpp"
#include "e3d/math/vec.hpp"

using namespace e3d;
using T = ScalarTraits<fx16>;

TEST_CASE("representação: o exemplo do documento") {
    // DIVERGÊNCIA COM O DOCUMENTO, encontrada por este teste.
    //
    // O §2.5.4 (main.tex:889) afirma: "o valor 3,14 corresponde ao inteiro
    // 3,14 x 65536 = 205887". A conta não fecha:
    //
    //     3,14      x 65536 = 205783,04
    //     pi        x 65536 = 205887,42
    //
    // O número 205887 é o de PI, não o de 3,14. O texto enuncia a constante
    // truncada e apresenta o resultado da constante cheia. O mesmo erro está no
    // guia de montagem, de onde veio.
    //
    // A implementação segue a definição, não o exemplo.
    CHECK(T::from_float(3.14f).v == 205783);
    CHECK(T::from_float(3.14159265f).v == 205887);
    CHECK(T::to_float(T::from_float(3.14f)) == doctest::Approx(3.14f).epsilon(1e-4));
    CHECK(T::one().v == 65536);
    CHECK(T::from_int(1).v == 65536);
    CHECK(T::from_int(-3).v == -3 * 65536);
    CHECK(T::half().v == 32768);
}

TEST_CASE("soma e subtração são idênticas às de inteiros") {
    // Documento, §2.5.4: "a soma e a subtração são operações idênticas às de
    // inteiros" — o que se verifica somando as representações cruas.
    const fx16 a = T::from_float(1.5f);
    const fx16 b = T::from_float(2.25f);
    CHECK((a + b).v == a.v + b.v);
    CHECK((a - b).v == a.v - b.v);
    CHECK(T::to_float(a + b) == doctest::Approx(3.75f));
}

TEST_CASE("multiplicação: (a*b) >> 16, eq. 14") {
    const fx16 a = T::from_float(2.0f);
    const fx16 b = T::from_float(3.5f);
    CHECK(T::to_float(a * b) == doctest::Approx(7.0f).epsilon(1e-4));
    CHECK(T::to_float(T::from_float(-2.5f) * T::from_float(4.0f)) ==
          doctest::Approx(-10.0f).epsilon(1e-4));
    // Neutro e absorvente.
    CHECK((a * T::one()).v == a.v);
    CHECK((a * T::zero()).v == 0);
}

TEST_CASE("a multiplicação usa acumulador de 64 bits") {
    // Este é o teste que pega o erro clássico. Multiplicando em 32 bits, o
    // produto de dois valores da ordem de 100 já perde os bits altos: raw seria
    // 6553600, e 6553600^2 = 4,3e13 estoura int32 muito antes do >> 16.
    const fx16 a = T::from_int(100);
    const fx16 b = T::from_int(120);
    CHECK(T::to_float(a * b) == doctest::Approx(12000.0f).epsilon(1e-4));

    // Perto do limite da faixa (+-32768), o produto ainda precisa fechar.
    CHECK(T::to_float(T::from_int(180) * T::from_int(180)) ==
          doctest::Approx(32400.0f).epsilon(1e-3));
}

TEST_CASE("divisão promove o numerador antes de deslocar") {
    CHECK(T::to_float(T::from_float(7.0f) / T::from_float(2.0f)) ==
          doctest::Approx(3.5f).epsilon(1e-4));
    CHECK(T::to_float(T::from_int(1) / T::from_int(3)) ==
          doctest::Approx(1.0f / 3.0f).epsilon(1e-4));
    // Divisão por zero devolve zero em vez de comportamento indefinido: em ponto
    // fixo não existe infinito nem NaN para sinalizar o erro adiante.
    CHECK((T::one() / T::zero()).v == 0);
}

TEST_CASE("recíproco") {
    CHECK(T::to_float(T::recip(T::from_float(4.0f))) == doctest::Approx(0.25f).epsilon(1e-3));
    CHECK(T::to_float(T::recip(T::from_float(0.5f))) == doctest::Approx(2.0f).epsilon(1e-3));
    CHECK(T::recip(T::zero()).v == 0);
}

TEST_CASE("raiz quadrada bit a bit") {
    for (float x : {0.25f, 1.0f, 2.0f, 4.0f, 9.0f, 100.0f, 3600.0f, 30000.0f}) {
        const float got = T::to_float(T::sqrt(T::from_float(x)));
        CAPTURE(x);
        REQUIRE(got == doctest::Approx(std::sqrt(x)).epsilon(1e-3));
    }
    // Zero e negativo devolvem zero, não lixo.
    CHECK(T::sqrt(T::zero()).v == 0);
    CHECK(T::sqrt(T::from_float(-4.0f)).v == 0);
}

TEST_CASE("isqrt64 é exato") {
    for (std::uint64_t n : {0ull, 1ull, 2ull, 3ull, 4ull, 15ull, 16ull, 1000000ull,
                            4294967296ull, 1000000000000ull}) {
        const std::uint32_t r = detail::isqrt64(n);
        CAPTURE(n);
        REQUIRE(static_cast<std::uint64_t>(r) * r <= n);
        REQUIRE(static_cast<std::uint64_t>(r + 1) * (r + 1) > n);
    }
}

// ===========================================================================
// As três operações que existem para não estourar a faixa
// ===========================================================================

TEST_CASE("ratio: quociente pequeno de inteiros enormes") {
    // O caso real: baricêntrica = valor_de_aresta / area2, com ambos chegando a
    // 3e8 (orçamento de bits em clip.hpp). Converter qualquer um deles para
    // Q16.16 estouraria — a faixa é +-32768.
    CHECK(T::to_float(T::ratio(300000000, 600000000)) == doctest::Approx(0.5f).epsilon(1e-4));
    CHECK(T::to_float(T::ratio(1, 4)) == doctest::Approx(0.25f).epsilon(1e-4));
    CHECK(T::to_float(T::ratio(123456789, 123456789)) == doctest::Approx(1.0f).epsilon(1e-4));
    CHECK(T::ratio(5, 0).v == 0);

    // E a prova de que o caminho ingênuo estouraria mesmo:
    CHECK(static_cast<std::int64_t>(300000000) * 65536 > 2147483647LL);
}

TEST_CASE("div sobrevive a denominadores pequenos") {
    // O caso real: t = di / (di - dj) no recorte. O quociente está em [0, 1],
    // mas 1/(di-dj) é ilimitado quando as distâncias são próximas.
    const fx16 di = T::from_float(0.001f);
    const fx16 dj = T::from_float(-0.001f);
    const float t = T::to_float(T::div(di, di - dj));
    CHECK(t == doctest::Approx(0.5f).epsilon(1e-2));

    // Pelo recíproco, o valor intermediário 1/0,002 = 500 ainda caberia, mas
    // com distâncias dez mil vezes menores não caberia — e o resultado
    // continuaria sendo 0,5.
    const fx16 e = T::from_float(0.0001f);
    CHECK(T::to_float(T::div(e, e - (-e))) == doctest::Approx(0.5f).epsilon(0.05));
}

TEST_CASE("to_unit16 satura e não passa por valor não representável") {
    CHECK(T::to_unit16(T::zero()) == 0);
    CHECK(T::to_unit16(T::one()) == 0xFFFF);
    CHECK(T::to_unit16(T::from_float(-0.5f)) == 0);   // satura embaixo
    CHECK(T::to_unit16(T::from_float(2.0f)) == 0xFFFF);  // satura em cima
    CHECK(T::to_unit16(T::half()) == doctest::Approx(32767).epsilon(0.01));
    // 65535 em Q16.16 seria 4,29e9 — fora de int32. É por isso que a conversão
    // é uma operação e não uma multiplicação escrita no ponto de uso.
    CHECK(static_cast<std::int64_t>(65535) * 65536 > 2147483647LL);
}

TEST_CASE("to_subpixel arredonda para o mais próximo") {
    CHECK(T::to_subpixel(T::from_float(1.0f)) == 16);
    CHECK(T::to_subpixel(T::from_float(0.5f)) == 8);
    CHECK(T::to_subpixel(T::from_float(10.03125f)) == 161);  // 10,03125 * 16 = 160,5
    CHECK(T::to_subpixel(T::zero()) == 0);
    CHECK(T::to_subpixel(T::from_float(-1.0f)) == -16);
}

TEST_CASE("from_q15 alinha a tabela trigonométrica") {
    // A tabela é a mesma nas duas variantes de aritmética; só a conversão muda.
    // Q1.15 e Q16.16 diferem por um fator 2.
    CHECK(T::from_q15(32767).v == 65534);
    CHECK(T::from_q15(0).v == 0);
    CHECK(T::from_q15(-32767).v == -65534);
    CHECK(T::to_float(T::from_q15(16384)) == doctest::Approx(0.5f).epsilon(1e-3));
}

// ===========================================================================
// Vetores em ponto fixo
// ===========================================================================

TEST_CASE("álgebra vetorial em Q16.16") {
    using V = Vec3<fx16>;
    const V a{T::from_int(3), T::from_int(4), T::zero()};

    CHECK(T::to_float(length(a)) == doctest::Approx(5.0f).epsilon(1e-3));
    CHECK(T::to_float(dot(a, a)) == doctest::Approx(25.0f).epsilon(1e-3));

    const V n = normalize(a);
    CHECK(T::to_float(length(n)) == doctest::Approx(1.0f).epsilon(1e-2));
    CHECK(T::to_float(n.x) == doctest::Approx(0.6f).epsilon(1e-2));

    // Produto vetorial, regra da mão direita.
    const V x{T::one(), T::zero(), T::zero()};
    const V y{T::zero(), T::one(), T::zero()};
    const V z = cross(x, y);
    CHECK(T::to_float(z.z) == doctest::Approx(1.0f).epsilon(1e-3));
}

TEST_CASE("normalizar o vetor nulo não divide por zero") {
    using V = Vec3<fx16>;
    const V n = normalize(V{T::zero(), T::zero(), T::zero()});
    CHECK(n.x.v == 0);
    CHECK(n.y.v == 0);
    CHECK(n.z.v == 0);
}

TEST_CASE("o limite de faixa em normalize é length_sq, não |v|") {
    // length_sq precisa caber em +-32768, logo |v| <= 181. É o número que limita
    // a distância da câmera nas cenas — vale registrar porque a falha seria
    // silenciosa: geometria deformada, sem erro nenhum.
    using V     = Vec3<fx16>;
    const V ok  = {T::from_int(100), T::from_int(100), T::zero()};  // |v|^2 = 20000
    CHECK(T::to_float(length_sq(ok)) == doctest::Approx(20000.0f).epsilon(1e-2));
    CHECK(T::to_float(length(ok)) == doctest::Approx(141.42f).epsilon(1e-2));
}

// e3d/math/angle.hpp — ângulos binários e trigonometria por tabela.
//
// ÂNGULO BINÁRIO (BAM)
// Um ângulo é um uint16_t em que a volta completa é 65536. Três consequências:
//   - o wrap-around é o do próprio inteiro: somar ângulos nunca precisa de fmod
//   - indexar a tabela é um shift, não uma multiplicação seguida de conversão
//   - a indexação é IDÊNTICA em `float` e em Q16.16, porque é inteira
//
// A terceira é a razão de fundo. Se o caminho `float` chamasse sinf() da libm e
// o de ponto fixo usasse tabela, a comparação entre as duas variantes de
// aritmética carregaria junto uma diferença de precisão trigonométrica que não
// tem nada a ver com o fator sob teste (R6). Aqui as duas leem a mesma tabela,
// no mesmo índice, e só a conversão final para S difere.
//
// Custo: seno e cosseno são avaliados por objeto e por quadro — algumas dezenas
// de vezes —, nunca por pixel. A tabela existe por justiça experimental e para
// não depender da libm no alvo, não por desempenho.
#pragma once

#include <cstdint>

#include "e3d/math/scalar.hpp"

namespace e3d {

// Volta completa = 65536. Somar e subtrair ângulos é aritmética modular de graça.
using Angle = std::uint16_t;

inline constexpr Angle kAngle90  = 16384;
inline constexpr Angle kAngle180 = 32768;
inline constexpr Angle kAngle270 = 49152;

inline constexpr double kPi = 3.14159265358979323846;

constexpr Angle angle_from_degrees(double deg) noexcept {
    // 360 graus mapeia exatamente em 65536, que trunca de volta para 0.
    return static_cast<Angle>(static_cast<std::int64_t>(deg * (65536.0 / 360.0)) & 0xFFFF);
}

constexpr Angle angle_from_radians(double rad) noexcept {
    return static_cast<Angle>(static_cast<std::int64_t>(rad * (65536.0 / (2.0 * kPi))) & 0xFFFF);
}

constexpr double angle_to_radians(Angle a) noexcept {
    return static_cast<double>(a) * (2.0 * kPi / 65536.0);
}

// ---------------------------------------------------------------------------
// Tabela de seno: um quadrante, 1024 entradas, Q1.15.
//
// Orçamento de erro contra sin() em dupla precisão, medido pelos testes:
//   interpolação linear (h^2/8) ....... 3,0e-7   desprezível
//   arredondamento da tabela .......... 1,5e-5   +-0,5 LSB por entrada
//   truncagem do shift da interpolação  1,5e-5   +-0,5 LSB
//   convenção de escala 32767/32768 ... 3,1e-5   sistemático, máximo no pico
//   ------------------------------------------
//   total observado ................... 6,2e-5   ~2 LSB de Q1.15
// O termo dominante é a convenção do formato, não a tabela: em Q1.15 o valor 1,0
// não é representável, então sin(90 graus) vale 0,99997 por construção.
// Ocupa 2 KB, que no ESP32 ficam em flash mapeada e não custam SRAM.
//
// Gerada em tempo de compilação por série de Taylor: std::sin não é constexpr
// em C++17, e gerar por script criaria um arquivo que pode dessincronizar do
// código. Assim a tabela é reproduzível a partir da própria fonte.
// ---------------------------------------------------------------------------
inline constexpr int kSinBits    = 10;
inline constexpr int kSinQuarter = 1 << kSinBits;  // 1024

namespace detail {

// sin(x) para x em [0, pi/2]. Termos até x^11: o primeiro descartado vale
// ~5,7e-8 no pior caso (x = pi/2), muito abaixo do passo de Q1.15 (3,05e-5).
constexpr double taylor_sin(double x) noexcept {
    const double x2 = x * x;
    return x * (1.0 +
                x2 * (-1.0 / 6.0 +
                      x2 * (1.0 / 120.0 +
                            x2 * (-1.0 / 5040.0 +
                                  x2 * (1.0 / 362880.0 + x2 * (-1.0 / 39916800.0))))));
}

// kSinQuarter + 2 entradas: a interpolação lê v[i] e v[i+1], e i chega a
// kSinQuarter quando a posição espelhada cai exatamente em pi/2. A entrada extra
// evita um ramo no caminho comum só para tratar esse caso de borda.
struct SinTable {
    std::int16_t v[kSinQuarter + 2];
};

constexpr SinTable make_sin_table() noexcept {
    SinTable t{};
    for (int i = 0; i < kSinQuarter + 2; ++i) {
        const double x = (kPi * 0.5) * (static_cast<double>(i) / kSinQuarter);
        const double s = taylor_sin(x) * 32767.0;
        t.v[i] = static_cast<std::int16_t>(s + 0.5);
    }
    return t;
}

inline constexpr SinTable kSinTable = make_sin_table();

}  // namespace detail

// Seno em Q1.15.
//
// Duas decisões que parecem detalhe e não são:
//
// 1. O ESPELHAMENTO DOS QUADRANTES 1 E 3 É FEITO NA POSIÇÃO FINA (0..16384),
//    antes de indexar a tabela. Espelhar o índice já truncado — 1024 - (p >> 4)
//    em vez de (16384 - p) >> 4 — erra em uma entrada sempre que p não é
//    múltiplo de 16, e quebra sin(-a) == -sin(a). Uma assimetria dessas não
//    aparece como erro numérico: aparece como um objeto que gira de forma
//    ligeiramente diferente para cada lado.
//
// 2. INTERPOLAÇÃO LINEAR entre entradas vizinhas. Só truncar limitaria o erro ao
//    passo da tabela, 1,5e-3 — cinquenta vezes pior que a resolução de Q1.15, o
//    que tornaria a tabela o elo fraco da aritmética em vez do formato numérico.
//    Interpolando, o erro cai para ~3e-7 (h^2/8), abaixo de 1 LSB. Custa uma
//    multiplicação, num cálculo que roda por quadro e não por pixel.
//
// sin(90 graus) devolve 32767 e não 32768: em Q1.15 a escala é 1/32768, então o
// máximo representável é 0,99997.
constexpr std::int16_t sin_q15(Angle a) noexcept {
    constexpr int kFracBits = 14 - kSinBits;          // 4
    constexpr int kFracMask = (1 << kFracBits) - 1;   // 15

    const int quadrant = (a >> 14) & 3;
    int       pos      = a & 0x3FFF;                  // 0..16383 dentro do quadrante
    if (quadrant & 1) pos = 16384 - pos;              // quadrantes 1 e 3 espelham

    const int i    = pos >> kFracBits;                // 0..1024
    const int frac = pos & kFracMask;                 // 0..15
    const int v0   = detail::kSinTable.v[i];
    const int v1   = detail::kSinTable.v[i + 1];
    const int v    = v0 + (((v1 - v0) * frac) >> kFracBits);

    return static_cast<std::int16_t>((quadrant & 2) ? -v : v);
}

constexpr std::int16_t cos_q15(Angle a) noexcept {
    return sin_q15(static_cast<Angle>(a + kAngle90));
}

// A única parte dependente do tipo escalar: a conversão da tabela para S.
//
// Dentro de e3d estas funções são achadas por busca não-qualificada mesmo com
// <cmath> incluído. Fora, código que faça `using namespace e3d` precisa escrever
// e3d::sin<S>(a): a libc++ declara um template std::sin para tipos integrais, e
// os dois viram candidatos.
template <class S>
constexpr S sin(Angle a) noexcept {
    return ScalarTraits<S>::from_q15(sin_q15(a));
}

template <class S>
constexpr S cos(Angle a) noexcept {
    return ScalarTraits<S>::from_q15(cos_q15(a));
}

}  // namespace e3d

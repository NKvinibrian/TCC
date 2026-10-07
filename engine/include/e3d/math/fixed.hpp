// e3d/math/fixed.hpp — aritmética de ponto fixo Q16.16.
//
// Documento, §2.5.4 e eq. 14: um real x é representado pelo inteiro
// floor(x * 2^16); soma e subtração são idênticas às de inteiros, e a
// multiplicação precisa de um deslocamento de 16 bits para manter a escala.
//
// FAIXA E RESOLUÇÃO
//   representável   +-32768,0
//   resolução        2^-16 = 1,53e-5
//
// A faixa é a restrição real, e o documento a reconhece: "a adoção de ponto fixo
// compromete a faixa dinâmica dos números representáveis" (§2.5.4). O que isso
// significa na prática, para este pipeline:
//
//   coordenadas de cena       ate ~10          folgado
//   espaço de câmera          ate ~60          folgado
//   coordenadas de tela       ate 640          folgado (banda de guarda)
//   |v| em normalize()        ate 181          length_sq nao pode passar de 32768
//   valores de aresta         ate 3,1e8        NAO cabem — ficam em int32 puro
//   area2 do triangulo        ate 3,1e8        idem
//
// As duas últimas linhas são a razão de o rasterizador trabalhar em Q28.4
// inteiro e de ScalarTraits ter `ratio`: as grandezas grandes nunca viram
// escalar. O quociente entre elas, sim.
//
// POR QUE ISTO É UM FATOR DO EXPERIMENTO E NÃO UMA OTIMIZAÇÃO ÓBVIA
// O ESP32 TEM FPU por núcleo (documento, Quadro 5). Soma e multiplicação em
// float são rápidas lá; divisão e raiz quadrada, não. Do lado inteiro, o Xtensa
// LX6 tem divisor por hardware e instruções MULSH/MULUH que dão os 32 bits altos
// de um produto 32x32 — o que torna a multiplicação Q16.16 barata. Qual dos dois
// vence não é previsível de antemão, e é exatamente por isso que se mede.
//
// A consequência para o código: os dois caminhos precisam ser igualmente bem
// escritos (R6). Nenhuma operação abaixo é uma tradução ingênua de float.
#pragma once

#include <cstdint>

#include "e3d/math/scalar.hpp"

namespace e3d {

struct fx16 {
    std::int32_t v = 0;

    static constexpr int          kShift = 16;
    static constexpr std::int32_t kOne   = 1 << kShift;

    static constexpr fx16 raw(std::int32_t r) noexcept { return fx16{r}; }
};

// --- soma e subtração: idênticas às de inteiros (documento, §2.5.4) ----------
constexpr fx16 operator+(fx16 a, fx16 b) noexcept { return fx16::raw(a.v + b.v); }
constexpr fx16 operator-(fx16 a, fx16 b) noexcept { return fx16::raw(a.v - b.v); }
constexpr fx16 operator-(fx16 a) noexcept { return fx16::raw(-a.v); }

// --- multiplicação: (a*b) >> 16, com acumulador de 64 bits (eq. 14) ---------
//
// O int64 não é zelo excessivo: o produto de dois valores da ordem de 100 já
// ocupa (100*65536)^2 = 4,3e13 bits antes do deslocamento. Multiplicar em 32
// bits e depois deslocar perderia os bits altos em silêncio — e "em silêncio" é
// o ponto: o resultado não seria um erro, seria geometria errada.
constexpr fx16 operator*(fx16 a, fx16 b) noexcept {
    return fx16::raw(static_cast<std::int32_t>(
        (static_cast<std::int64_t>(a.v) * static_cast<std::int64_t>(b.v)) >> fx16::kShift));
}

// --- divisão: numerador promovido ANTES de subir a escala -------------------
//
// MULTIPLICAÇÃO POR kOne, NÃO DESLOCAMENTO À ESQUERDA. Em C++17, `x << n` com x
// negativo é comportamento INDEFINIDO — só passou a ser definido em C++20. O
// compilador rejeita a expressão em contexto constexpr, e fora dele o resultado
// fica à mercê do otimizador. A multiplicação gera o mesmo código e é definida.
//
// (O deslocamento à DIREITA de valor negativo, usado na multiplicação, é
// implementation-defined e não indefinido; todos os compiladores relevantes o
// implementam como deslocamento aritmético, que é o arredondamento para baixo
// que o ponto fixo espera. Trocá-lo por divisão mudaria o arredondamento para
// truncagem em direção a zero, introduzindo um viés dependente do sinal.)
constexpr fx16 operator/(fx16 a, fx16 b) noexcept {
    if (b.v == 0) return fx16::raw(0);
    return fx16::raw(static_cast<std::int32_t>(
        (static_cast<std::int64_t>(a.v) * fx16::kOne) / static_cast<std::int64_t>(b.v)));
}

constexpr fx16& operator+=(fx16& a, fx16 b) noexcept { a = a + b; return a; }
constexpr fx16& operator-=(fx16& a, fx16 b) noexcept { a = a - b; return a; }

constexpr bool operator==(fx16 a, fx16 b) noexcept { return a.v == b.v; }
constexpr bool operator!=(fx16 a, fx16 b) noexcept { return a.v != b.v; }
constexpr bool operator<(fx16 a, fx16 b) noexcept { return a.v < b.v; }
constexpr bool operator>(fx16 a, fx16 b) noexcept { return a.v > b.v; }
constexpr bool operator<=(fx16 a, fx16 b) noexcept { return a.v <= b.v; }
constexpr bool operator>=(fx16 a, fx16 b) noexcept { return a.v >= b.v; }

namespace detail {

// Raiz quadrada inteira de 64 bits, bit a bit, sem divisão e sem ponto
// flutuante. Restoring square root: 32 iterações de deslocamento, comparação e
// subtração — todas operações que qualquer MCU faz em um ciclo.
//
// Newton-Raphson convergiria mais rápido em contagem de iterações, mas cada uma
// custa uma divisão; num processador sem divisor rápido a conta se inverte.
constexpr std::uint32_t isqrt64(std::uint64_t n) noexcept {
    std::uint64_t resto = 0, raiz = 0;
    for (int i = 0; i < 32; ++i) {
        resto = (resto << 2) | (n >> 62);
        n <<= 2;
        raiz <<= 1;
        const std::uint64_t tentativa = (raiz << 1) | 1;
        if (resto >= tentativa) {
            resto -= tentativa;
            raiz |= 1;
        }
    }
    return static_cast<std::uint32_t>(raiz);
}

}  // namespace detail

template <>
struct ScalarTraits<fx16> {
    using Type = fx16;

    static constexpr const char* name() noexcept { return "fx16"; }

    static constexpr fx16 zero() noexcept { return fx16::raw(0); }
    static constexpr fx16 one() noexcept { return fx16::raw(fx16::kOne); }
    static constexpr fx16 half() noexcept { return fx16::raw(fx16::kOne / 2); }

    static constexpr fx16 from_int(int v) noexcept {
        return fx16::raw(static_cast<std::int32_t>(v) * fx16::kOne);
    }
    static constexpr fx16 from_float(float f) noexcept {
        return fx16::raw(static_cast<std::int32_t>(f * 65536.0f + (f >= 0.0f ? 0.5f : -0.5f)));
    }
    static constexpr float to_float(fx16 v) noexcept {
        return static_cast<float>(v.v) * (1.0f / 65536.0f);
    }
    // Trunca em direção a zero, como a conversão de float para int em C++.
    static constexpr int to_int(fx16 v) noexcept { return v.v / fx16::kOne; }

    // Q1.15 -> Q16.16: as escalas diferem por um fator 2. A tabela
    // trigonométrica é a MESMA nas duas variantes de aritmética; só esta
    // conversão muda (R6).
    static constexpr fx16 from_q15(std::int16_t v) noexcept {
        return fx16::raw(static_cast<std::int32_t>(v) * 2);
    }

    // Q16.16 -> Q28.4, com arredondamento ao mais próximo. Truncar deslocaria
    // toda a geometria meio subpixel em direção à origem.
    static constexpr std::int32_t to_subpixel(fx16 v) noexcept {
        return static_cast<std::int32_t>(
            ((static_cast<std::int64_t>(v.v) * 16) + 32768) >> fx16::kShift);
    }

    // sqrt(x) em Q16.16 é isqrt(x_raw << 16): a escala de saída precisa de meio
    // deslocamento, e como não existe meio deslocamento, o operando é que é
    // deslocado inteiro antes da raiz.
    static constexpr fx16 sqrt(fx16 v) noexcept {
        if (v.v <= 0) return zero();
        return fx16::raw(static_cast<std::int32_t>(
            detail::isqrt64(static_cast<std::uint64_t>(v.v) << fx16::kShift)));
    }

    static constexpr fx16 recip(fx16 v) noexcept {
        if (v.v == 0) return zero();
        return fx16::raw(static_cast<std::int32_t>((std::int64_t{1} << 32) / v.v));
    }

    static constexpr fx16 rsqrt(fx16 v) noexcept { return recip(sqrt(v)); }

    // --- as três operações que existem para não estourar a faixa ------------

    // Quociente de dois inteiros que podem ser enormes. O numerador é promovido
    // e deslocado ANTES da divisão: nenhum dos operandos chega a virar escalar.
    static constexpr fx16 ratio(std::int32_t num, std::int32_t den) noexcept {
        if (den == 0) return zero();
        return fx16::raw(static_cast<std::int32_t>(
            (static_cast<std::int64_t>(num) * fx16::kOne) / static_cast<std::int64_t>(den)));
    }

    // Coordenada baricêntrica sem divisão por pixel: o recíproco da área é
    // calculado uma vez por triângulo, e cada pixel paga uma multiplicação de 64
    // bits em vez de uma divisão de 64 bits, que no Xtensa é rotina de software.
    //
    // ESCALA 2^60. Um recíproco em Q0.32 perderia precisão justamente nos
    // triângulos grandes: com área dobrada de 3e8, 2^32/área vale ~14, e o
    // truncamento erraria a baricêntrica em até 7%. Com 2^60 o erro relativo
    // fica abaixo de 1e-9. E o produto não estoura: para um pixel coberto, o
    // numerador não passa de área + 3 (o viés top-left), então num * recip <=
    // (área + 3) * 2^60 / área <= 2^62. O deslocamento de 44 leva de 2^60 a
    // Q16.16. Difere de ratio() em no máximo um LSB, por truncamento.
    using AreaRecip = std::int64_t;
    static constexpr std::int64_t area_recip(std::int32_t area2) noexcept {
        return area2 > 0 ? (std::int64_t{1} << 60) / area2 : 0;
    }
    static constexpr fx16 bary(std::int32_t num, std::int64_t recip) noexcept {
        return fx16::raw(static_cast<std::int32_t>((static_cast<std::int64_t>(num) * recip) >> 44));
    }

    static constexpr fx16 div(fx16 a, fx16 b) noexcept { return a / b; }

    static constexpr std::uint16_t to_unit16(fx16 t) noexcept {
        if (t.v <= 0) return 0;
        if (t.v >= fx16::kOne) return 0xFFFF;
        // t.v está em [0, 65536); multiplicar por 65535 e deslocar mantém tudo
        // em int64 e não passa por nenhum valor não representável em Q16.16.
        return static_cast<std::uint16_t>(
            (static_cast<std::int64_t>(t.v) * 65535) >> fx16::kShift);
    }

    static constexpr fx16 abs(fx16 v) noexcept { return v.v < 0 ? -v : v; }
    static constexpr fx16 min(fx16 a, fx16 b) noexcept { return a.v < b.v ? a : b; }
    static constexpr fx16 max(fx16 a, fx16 b) noexcept { return a.v > b.v ? a : b; }
};

}  // namespace e3d

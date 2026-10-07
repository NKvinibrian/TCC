// e3d/math/scalar.hpp — o tipo numérico como parâmetro do pipeline.
//
// FATOR "ARITMÉTICA" DO EXPERIMENTO (documento, §4.5.1)
// Todo o resto da matemática é template em S. Trocar `float` por `fx16` na F1b
// não altera uma linha de Vec, Mat ou das transformações — que é a condição
// para que o experimento compare algoritmos, e não implementações (R6).
//
// Os operadores aritméticos NÃO estão aqui: para `float` são nativos e para
// `fx16` serão sobrecarregados no próprio tipo. Aqui ficam só as operações que
// não têm forma comum: raiz, recíproco, conversões e constantes.
#pragma once

#include <cmath>
#include <cstdint>

namespace e3d {

template <class S>
struct ScalarTraits;

template <>
struct ScalarTraits<float> {
    using Type = float;

    static constexpr const char* name() noexcept { return "float"; }

    static constexpr float zero() noexcept { return 0.0f; }
    static constexpr float one() noexcept { return 1.0f; }
    static constexpr float half() noexcept { return 0.5f; }

    static constexpr float from_int(int v) noexcept { return static_cast<float>(v); }
    static constexpr float from_float(float v) noexcept { return v; }
    static constexpr float to_float(float v) noexcept { return v; }
    static constexpr int   to_int(float v) noexcept { return static_cast<int>(v); }

    // Q1.15 -> S. A tabela trigonométrica é armazenada nesse formato e é a mesma
    // nas duas variantes de aritmética; só a conversão para S muda.
    static constexpr float from_q15(std::int16_t v) noexcept {
        return static_cast<float>(v) * (1.0f / 32768.0f);
    }

    // Para o subpixel Q28.4 do rasterizador (raster/tri.hpp). Arredonda para o
    // inteiro mais próximo em vez de truncar: truncar deslocaria toda a
    // geometria meio subpixel para a origem, o que aparece como assimetria na
    // borda dos triângulos.
    static std::int32_t to_subpixel(float v) noexcept {
        return static_cast<std::int32_t>(v * 16.0f + (v >= 0.0f ? 0.5f : -0.5f));
    }

    static float sqrt(float v) noexcept { return std::sqrt(v); }
    static float recip(float v) noexcept { return 1.0f / v; }
    static float rsqrt(float v) noexcept { return 1.0f / std::sqrt(v); }

    // --- Operações que existem para NÃO estourar a faixa em ponto fixo -------
    //
    // Em float as três são triviais e poderiam ser escritas no ponto de uso. Em
    // Q16.16 não: a faixa é +-32768, e escrever a mesma conta de forma ingênua
    // estoura em silêncio. Como o valor FINAL é sempre pequeno, o que precisa
    // mudar é o caminho até ele — daí serem operações, e não composições.

    // Razão de dois inteiros que podem ser enormes, com quociente pequeno.
    // Caso real: baricêntrica = valor_de_aresta / area2, com ambos chegando a
    // 3e8 e o resultado em [0, 1]. Converter cada um para escalar antes de
    // dividir estouraria os dois.
    static float ratio(std::int32_t num, std::int32_t den) noexcept {
        return static_cast<float>(num) / static_cast<float>(den);
    }

    // Coordenada baricêntrica sem divisão por pixel. A razão acima, aplicada a
    // cada pixel, custaria três divisões por fragmento — e no ESP32 a divisão
    // em float não é instrução da FPU, é uma sequência de software. O recíproco
    // da área é calculado UMA vez por triângulo (area_recip) e cada pixel
    // multiplica (bary): é a interpolação linear em espaço de tela, sem a
    // divisão que só a correção perspectiva exigiria (§2.4.2, fora do escopo).
    using AreaRecip = float;
    static float area_recip(std::int32_t area2) noexcept {
        return 1.0f / static_cast<float>(area2);
    }
    static float bary(std::int32_t num, float recip) noexcept {
        return static_cast<float>(num) * recip;
    }

    // Divisão direta, em vez de multiplicar pelo recíproco. Caso real: o
    // parâmetro t do recorte, di / (di - dj). O quociente está em [0, 1], mas o
    // recíproco isolado é ilimitado quando o denominador é pequeno.
    static float div(float a, float b) noexcept { return a / b; }

    // Valor em [0, 1] para a faixa inteira de 16 bits. Caso real: profundidade.
    // A constante 65535 não é representável em Q16.16.
    static std::uint16_t to_unit16(float t) noexcept {
        if (t <= 0.0f) return 0;
        if (t >= 1.0f) return 0xFFFF;
        return static_cast<std::uint16_t>(t * 65535.0f);
    }

    static constexpr float abs(float v) noexcept { return v < 0.0f ? -v : v; }
    static constexpr float min(float a, float b) noexcept { return a < b ? a : b; }
    static constexpr float max(float a, float b) noexcept { return a > b ? a : b; }
};

}  // namespace e3d

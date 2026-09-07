// e3d/core/depth.hpp — profundidade armazenada, 16 bits.
//
// POR QUE 16 BITS E NÃO O TIPO ESCALAR
// Guardar a profundidade em `S` custaria 4 bytes por pixel — 300 KB para
// 320x240, mais que a SRAM disponível junto com o framebuffer. O documento
// (§2.2.2 e §4.2) dimensiona o z-buffer em 16 bits por pixel, 150 KB, e é essa a
// conta que o experimento compara com o custo de ordenação do algoritmo do
// pintor. Usar outro tamanho aqui invalidaria a comparação declarada.
//
// Com a renderização em bandas o custo real cai para 25 KB (320x40), que é o que
// torna a variante z-buffer viável no alvo (PLANO.md, risco 2). Os 150 KB
// continuam sendo o número de referência do documento.
//
// CONVENÇÃO: valor menor = mais perto. NDC -1 (plano near) vira 0, NDC +1
// (plano far) vira 65535. O teste é `novo < guardado`.
#pragma once

#include <cstdint>

#include "e3d/math/scalar.hpp"

namespace e3d {

using Depth = std::uint16_t;

inline constexpr Depth kDepthFar = 0xFFFF;

// NDC [-1, 1] -> [0, 65535], com saturação nas pontas.
//
// A saturação é necessária: o recorte garante z >= -1 nos vértices, mas a
// interpolação em ponto fixo pode passar alguns LSB da borda, e um wrap-around
// silencioso poria o fragmento mais distante à frente de tudo.
template <class S>
inline Depth to_depth(S z_ndc) noexcept {
    using T = ScalarTraits<S>;
    const S half = T::half();
    const S t = (z_ndc + T::one()) * half;  // [0, 1]
    // to_unit16 satura nas pontas. A constante 65535 não é representável em
    // Q16.16 (seria 4,29e9), então a conversão precisa ser uma operação do tipo
    // escalar e não uma multiplicação escrita aqui.
    return T::to_unit16(t);
}

}  // namespace e3d

// e3d/pipeline/cull.hpp — backface culling.
//
// Documento, §2.7.3 e eq. 15: descarta-se a face quando N . V <= 0.
//
// Fator do experimento (ligado/desligado), por isso é parâmetro de template e
// não um `if` em tempo de execução: na variante desligada o teste some
// inteiramente do binário (R2, R3).
#pragma once

#include <cstdint>

#include "e3d/core/mesh.hpp"
#include "e3d/math/fixed.hpp"
#include "e3d/math/vec.hpp"

namespace e3d {

// Normal da face pela regra da mão direita, com vértices em sentido
// anti-horário vistos de fora (convenção de OpenGL). Inverter a ordem dos
// vértices inverte a normal — é assim que a orientação da face é codificada.
//
// NÃO normalizada: o critério de culling usa só o SINAL do produto escalar, e
// normalizar custaria uma raiz quadrada por triângulo sem alterar o resultado.
template <class S>
constexpr Vec3<S> face_normal(const Vec3<S>& a, const Vec3<S>& b, const Vec3<S>& c) noexcept {
    return cross(b - a, c - a);
}

// Q16.16: o mesmo produto vetorial, com os produtos em 64 bits e o resultado
// reescalado.
//
// NÃO É OTIMIZAÇÃO, É CORREÇÃO. Com cada produto truncado a Q16.16, uma aresta
// da ordem de 0,01 gera produtos de ~6 unidades, e a normal de um triângulo
// pequeno perde quase todos os bits. Medido no bule (apps/qualidade): o culling
// errava o sinal de até 8 triângulos por quadro, e o sombreamento plano, que
// normaliza esta normal a cada quadro, recebia vetores de comprimento errado —
// ou nulos, quando o quadrado do comprimento truncava a zero —, acendendo e
// apagando faces inteiras. A variante float não tem o problema, e deixá-lo na
// fx16 faria o fator "Aritmética" medir um defeito de implementação, e não o
// formato (R6).
//
// Só a DIREÇÃO é usada — o sinal no culling, a direção normalizada no
// sombreamento plano —, então a escala é livre. Ela leva a maior componente a
// [2^14, 2^15) unidades: 15 bits significativos, e folga para que N . a, no
// culling, não estoure com vértices a dezenas de unidades da câmera.
inline constexpr Vec3<fx16> face_normal(const Vec3<fx16>& a, const Vec3<fx16>& b,
                                        const Vec3<fx16>& c) noexcept {
    using I = std::int64_t;
    I ux = I{b.x.v} - a.x.v, uy = I{b.y.v} - a.y.v, uz = I{b.z.v} - a.z.v;
    I vx = I{c.x.v} - a.x.v, vy = I{c.y.v} - a.y.v, vz = I{c.z.v} - a.z.v;

    // Arestas acima de 2^30 unidades cruas (16.384,0) estourariam os produtos.
    // Não ocorre nas cenas — mas a função não pode depender disso.
    const auto absv = [](I x) { return x < 0 ? -x : x; };
    const auto maxv = [](I p, I q) { return p > q ? p : q; };
    const I    mu   = maxv(maxv(maxv(absv(ux), absv(uy)), maxv(absv(uz), absv(vx))),
                           maxv(absv(vy), absv(vz)));
    if (mu >= (I{1} << 30)) {
        const int k = (64 - __builtin_clzll(static_cast<unsigned long long>(mu))) - 30;
        ux >>= k, uy >>= k, uz >>= k, vx >>= k, vy >>= k, vz >>= k;
    }

    I nx = uy * vz - uz * vy;  // Q32.32, exato
    I ny = uz * vx - ux * vz;
    I nz = ux * vy - uy * vx;

    const I m = maxv(absv(nx), maxv(absv(ny), absv(nz)));
    if (m == 0) return {fx16::raw(0), fx16::raw(0), fx16::raw(0)};

    // Desloca para que a maior componente ocupe 15 bits. Multiplicação, e não
    // `<<`, no sentido de aumentar: deslocar negativo à esquerda é indefinido
    // em C++17 (ver fixed.hpp).
    const int bits = 64 - __builtin_clzll(static_cast<unsigned long long>(m));
    if (bits > 15) {
        const int s = bits - 15;
        nx >>= s, ny >>= s, nz >>= s;
    } else if (bits < 15) {
        const I f = I{1} << (15 - bits);
        nx *= f, ny *= f, nz *= f;
    }
    return {fx16::raw(static_cast<std::int32_t>(nx)), fx16::raw(static_cast<std::int32_t>(ny)),
            fx16::raw(static_cast<std::int32_t>(nz))};
}

// Verdadeiro quando a face está de costas para o observador.
//
// Em espaço de câmera o observador está na origem, então o vetor de visão que
// parte do triângulo em direção à câmera é V = -a. O critério do documento,
// N . V <= 0, vira N . (-a) <= 0, ou seja N . a >= 0.
template <class S>
constexpr bool is_backface(const Vec3<S>& a, const Vec3<S>& b, const Vec3<S>& c) noexcept {
    return dot(face_normal(a, b, c), a) >= ScalarTraits<S>::zero();
}

}  // namespace e3d

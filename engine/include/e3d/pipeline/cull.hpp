// e3d/pipeline/cull.hpp — backface culling.
//
// Documento, §2.7.3 e eq. 15: descarta-se a face quando N . V <= 0.
//
// Fator do experimento (ligado/desligado), por isso é parâmetro de template e
// não um `if` em tempo de execução: na variante desligada o teste some
// inteiramente do binário (R2, R3).
#pragma once

#include "e3d/core/mesh.hpp"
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

// e3d/math/vec.hpp — vetores 2D, 3D e 4D, template no tipo escalar.
//
// Só operadores e funções livres: nenhum construtor, nenhum destrutor, nenhum
// membro virtual. São agregados POD, o que garante inicialização por chave e
// permite que arrays de vértices sejam `const` e fiquem em flash no ESP32.
//
// Convenção de mão direita, +Y para cima, câmera olhando ao longo de -Z
// (documento, §2.5.2).
#pragma once

#include "e3d/math/scalar.hpp"

namespace e3d {

// ---------------------------------------------------------------------------
template <class S>
struct Vec2 {
    S x, y;
};

template <class S>
struct Vec3 {
    S x, y, z;
};

template <class S>
struct Vec4 {
    S x, y, z, w;
};

// ---------------------------------------------------------------------------
// Vec3
// ---------------------------------------------------------------------------
template <class S>
constexpr Vec3<S> operator+(const Vec3<S>& a, const Vec3<S>& b) noexcept {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

template <class S>
constexpr Vec3<S> operator-(const Vec3<S>& a, const Vec3<S>& b) noexcept {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

template <class S>
constexpr Vec3<S> operator-(const Vec3<S>& a) noexcept {
    return {-a.x, -a.y, -a.z};
}

template <class S>
constexpr Vec3<S> operator*(const Vec3<S>& a, S k) noexcept {
    return {a.x * k, a.y * k, a.z * k};
}

template <class S>
constexpr Vec3<S> operator*(S k, const Vec3<S>& a) noexcept {
    return a * k;
}

// Produto componente a componente. Usado em iluminação, onde cada canal de cor
// é atenuado independentemente — não confundir com produto escalar.
template <class S>
constexpr Vec3<S> mul_elem(const Vec3<S>& a, const Vec3<S>& b) noexcept {
    return {a.x * b.x, a.y * b.y, a.z * b.z};
}

template <class S>
constexpr bool operator==(const Vec3<S>& a, const Vec3<S>& b) noexcept {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

template <class S>
constexpr bool operator!=(const Vec3<S>& a, const Vec3<S>& b) noexcept {
    return !(a == b);
}

template <class S>
constexpr S dot(const Vec3<S>& a, const Vec3<S>& b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

// Regra da mão direita. É o que produz a normal de uma face a partir de duas
// arestas, e é dele que sai o sinal do backface culling (documento, §2.7.3).
template <class S>
constexpr Vec3<S> cross(const Vec3<S>& a, const Vec3<S>& b) noexcept {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

template <class S>
constexpr S length_sq(const Vec3<S>& a) noexcept {
    return dot(a, a);
}

template <class S>
S length(const Vec3<S>& a) noexcept {
    return ScalarTraits<S>::sqrt(length_sq(a));
}

// Vetor nulo devolve vetor nulo em vez de dividir por zero. Em ponto fixo a
// divisão por zero não gera NaN — gera lixo silencioso que só aparece como
// triângulo deformado na tela, muito longe da causa.
template <class S>
Vec3<S> normalize(const Vec3<S>& a) noexcept {
    const S len2 = length_sq(a);
    if (len2 == ScalarTraits<S>::zero()) return {ScalarTraits<S>::zero(), ScalarTraits<S>::zero(),
                                                 ScalarTraits<S>::zero()};
    return a * ScalarTraits<S>::rsqrt(len2);
}

// ---------------------------------------------------------------------------
// Vec4 / homogêneas
// ---------------------------------------------------------------------------
template <class S>
constexpr Vec4<S> operator+(const Vec4<S>& a, const Vec4<S>& b) noexcept {
    return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w};
}

template <class S>
constexpr Vec4<S> operator-(const Vec4<S>& a, const Vec4<S>& b) noexcept {
    return {a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w};
}

template <class S>
constexpr Vec4<S> operator*(const Vec4<S>& a, S k) noexcept {
    return {a.x * k, a.y * k, a.z * k, a.w * k};
}

template <class S>
constexpr bool operator==(const Vec4<S>& a, const Vec4<S>& b) noexcept {
    return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w;
}

template <class S>
constexpr S dot(const Vec4<S>& a, const Vec4<S>& b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

// Ponto: w = 1, sofre translação. Direção: w = 0, não sofre.
template <class S>
constexpr Vec4<S> point4(const Vec3<S>& v) noexcept {
    return {v.x, v.y, v.z, ScalarTraits<S>::one()};
}

template <class S>
constexpr Vec4<S> dir4(const Vec3<S>& v) noexcept {
    return {v.x, v.y, v.z, ScalarTraits<S>::zero()};
}

template <class S>
constexpr Vec3<S> xyz(const Vec4<S>& v) noexcept {
    return {v.x, v.y, v.z};
}

// Divisão perspectiva: clip space -> NDC. Quem chama precisa garantir w != 0,
// o que é papel do clipping contra o plano near (F2).
template <class S>
Vec3<S> perspective_divide(const Vec4<S>& v) noexcept {
    const S inv_w = ScalarTraits<S>::recip(v.w);
    return {v.x * inv_w, v.y * inv_w, v.z * inv_w};
}

}  // namespace e3d

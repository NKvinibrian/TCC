// e3d/math/mat.hpp — matrizes 4x4 em coordenadas homogêneas.
//
// ARMAZENAMENTO ROW-MAJOR, m[linha*4 + coluna].
// Escolhido para que o código possa ser conferido linha a linha contra as
// equações 2 a 8 do documento: a translação fica na quarta coluna, como está
// escrito lá. Com column-major a leitura ficaria transposta em relação ao texto
// que a banca vai ler, e conferir viraria exercício de tradução mental.
//
// Vetores são coluna: v' = M * v.
#pragma once

#include "e3d/math/scalar.hpp"
#include "e3d/math/vec.hpp"

namespace e3d {

template <class S>
struct Mat4 {
    S m[16];

    constexpr S  operator()(int r, int c) const noexcept { return m[r * 4 + c]; }
    constexpr S& operator()(int r, int c) noexcept { return m[r * 4 + c]; }
};

template <class S>
constexpr Mat4<S> mat4_identity() noexcept {
    const S o = ScalarTraits<S>::one();
    const S z = ScalarTraits<S>::zero();
    return Mat4<S>{{o, z, z, z,
                    z, o, z, z,
                    z, z, o, z,
                    z, z, z, o}};
}

template <class S>
constexpr Mat4<S> mat4_zero() noexcept {
    const S z = ScalarTraits<S>::zero();
    return Mat4<S>{{z, z, z, z, z, z, z, z, z, z, z, z, z, z, z, z}};
}

// C = A * B. Aplicar C a um vetor equivale a aplicar B e depois A.
//
// NOTA PARA A F1b (ponto fixo): a acumulação usa o operador+ de S, ou seja em
// Q16.16 cada produto é truncado antes de somar, acumulando até 4 LSB de erro
// por elemento. Se a cadeia projeção*view*model mostrar deriva visível, o
// conserto é acumular em int64 e truncar uma vez só — e fica contido nesta
// função, sem afetar nenhum ponto de chamada.
template <class S>
constexpr Mat4<S> operator*(const Mat4<S>& a, const Mat4<S>& b) noexcept {
    Mat4<S> r = mat4_zero<S>();
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            S sum = ScalarTraits<S>::zero();
            for (int k = 0; k < 4; ++k) sum = sum + a(i, k) * b(k, j);
            r(i, j) = sum;
        }
    }
    return r;
}

template <class S>
constexpr Vec4<S> operator*(const Mat4<S>& a, const Vec4<S>& v) noexcept {
    return {a(0, 0) * v.x + a(0, 1) * v.y + a(0, 2) * v.z + a(0, 3) * v.w,
            a(1, 0) * v.x + a(1, 1) * v.y + a(1, 2) * v.z + a(1, 3) * v.w,
            a(2, 0) * v.x + a(2, 1) * v.y + a(2, 2) * v.z + a(2, 3) * v.w,
            a(3, 0) * v.x + a(3, 1) * v.y + a(3, 2) * v.z + a(3, 3) * v.w};
}

// Ponto (w = 1): sofre translação. Devolve Vec4 porque depois da projeção o w
// resultante é justamente o que a divisão perspectiva precisa.
template <class S>
constexpr Vec4<S> transform_point(const Mat4<S>& a, const Vec3<S>& v) noexcept {
    return a * point4(v);
}

// Direção (w = 0): imune à translação. É o caso das normais sob transformações
// rígidas — com escala não-uniforme seria preciso a inversa transposta, que este
// trabalho não usa porque as cenas-teste não têm escala anisotrópica.
template <class S>
constexpr Vec3<S> transform_dir(const Mat4<S>& a, const Vec3<S>& v) noexcept {
    return {a(0, 0) * v.x + a(0, 1) * v.y + a(0, 2) * v.z,
            a(1, 0) * v.x + a(1, 1) * v.y + a(1, 2) * v.z,
            a(2, 0) * v.x + a(2, 1) * v.y + a(2, 2) * v.z};
}

template <class S>
constexpr Mat4<S> transpose(const Mat4<S>& a) noexcept {
    Mat4<S> r = mat4_zero<S>();
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) r(i, j) = a(j, i);
    return r;
}

}  // namespace e3d

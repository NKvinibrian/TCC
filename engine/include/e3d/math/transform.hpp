// e3d/math/transform.hpp — as matrizes do pipeline geométrico.
//
// Cada função abaixo corresponde a uma equação numerada do documento; a
// referência está no comentário de cada uma, para que a conferência contra o
// texto seja direta.
#pragma once

#include "e3d/math/angle.hpp"
#include "e3d/math/mat.hpp"
#include "e3d/math/scalar.hpp"
#include "e3d/math/vec.hpp"

namespace e3d {

// Documento, eq. 4 (eq:translacao).
template <class S>
constexpr Mat4<S> translation(S tx, S ty, S tz) noexcept {
    Mat4<S> r = mat4_identity<S>();
    r(0, 3)   = tx;
    r(1, 3)   = ty;
    r(2, 3)   = tz;
    return r;
}

template <class S>
constexpr Mat4<S> translation(const Vec3<S>& t) noexcept {
    return translation(t.x, t.y, t.z);
}

// Documento, eq. 5 (eq:escala).
template <class S>
constexpr Mat4<S> scaling(S sx, S sy, S sz) noexcept {
    Mat4<S> r = mat4_identity<S>();
    r(0, 0)   = sx;
    r(1, 1)   = sy;
    r(2, 2)   = sz;
    return r;
}

template <class S>
constexpr Mat4<S> scaling(S s) noexcept {
    return scaling(s, s, s);
}

// Documento, eq. 6 (eq:rotx).
template <class S>
constexpr Mat4<S> rotation_x(Angle a) noexcept {
    const S c = cos<S>(a);
    const S s = sin<S>(a);
    Mat4<S> r = mat4_identity<S>();
    r(1, 1)   = c;
    r(1, 2)   = -s;
    r(2, 1)   = s;
    r(2, 2)   = c;
    return r;
}

// Documento, eq. 7 (eq:roty).
template <class S>
constexpr Mat4<S> rotation_y(Angle a) noexcept {
    const S c = cos<S>(a);
    const S s = sin<S>(a);
    Mat4<S> r = mat4_identity<S>();
    r(0, 0)   = c;
    r(0, 2)   = s;
    r(2, 0)   = -s;
    r(2, 2)   = c;
    return r;
}

// Documento, eq. 8 (eq:rotz).
template <class S>
constexpr Mat4<S> rotation_z(Angle a) noexcept {
    const S c = cos<S>(a);
    const S s = sin<S>(a);
    Mat4<S> r = mat4_identity<S>();
    r(0, 0)   = c;
    r(0, 1)   = -s;
    r(1, 0)   = s;
    r(1, 1)   = c;
    return r;
}

// Documento, eq. 9 (eq:model) — M_model = T * Rz * Ry * Rx * S.
// A ordem importa: escala primeiro (no espaço do objeto), depois orientação,
// translação por último. Inverter produz o objeto transladado e então girado em
// torno da origem do mundo, que raramente é o pretendido.
template <class S>
constexpr Mat4<S> model_matrix(const Vec3<S>& translate, Angle rx, Angle ry, Angle rz,
                               const Vec3<S>& scale) noexcept {
    return translation(translate) * rotation_z<S>(rz) * rotation_y<S>(ry) * rotation_x<S>(rx) *
           scaling(scale.x, scale.y, scale.z);
}

// Documento, eqs. 10 e 11 (eq:lookat-base, eq:view) — matriz de visão look-at.
//
// A base (u, v, w) é ortonormal e w aponta DA cena PARA a câmera, oposto à
// direção de visada, de modo que a câmera olhe ao longo de -w no novo
// referencial. A coluna direita é -(base . eye), que é o que aplica a translação
// inversa: mover a câmera para a direita equivale a mover a cena para a esquerda.
template <class S>
Mat4<S> look_at(const Vec3<S>& eye, const Vec3<S>& center, const Vec3<S>& up) noexcept {
    const Vec3<S> w = normalize(eye - center);
    const Vec3<S> u = normalize(cross(up, w));
    const Vec3<S> v = cross(w, u);

    Mat4<S> r = mat4_identity<S>();
    r(0, 0) = u.x;  r(0, 1) = u.y;  r(0, 2) = u.z;  r(0, 3) = -dot(u, eye);
    r(1, 0) = v.x;  r(1, 1) = v.y;  r(1, 2) = v.z;  r(1, 3) = -dot(v, eye);
    r(2, 0) = w.x;  r(2, 1) = w.y;  r(2, 2) = w.z;  r(2, 3) = -dot(w, eye);
    return r;
}

// Documento, eq. 12 (eq:projecao) — projeção perspectiva, f = 1 / tan(fov/2).
//
// A linha 3 é (0, 0, -1, 0): é ela que copia -z_camera para w_clip, e é a
// divisão por esse w que produz o encolhimento com a distância. Depois da
// divisão, z_near mapeia em -1 e z_far em +1.
template <class S>
Mat4<S> perspective(Angle fov, S aspect, S z_near, S z_far) noexcept {
    using T = ScalarTraits<S>;
    // f = 1/tan(fov/2) = cos(fov/2) / sin(fov/2)
    const Angle half = static_cast<Angle>(fov / 2);
    const S     f    = cos<S>(half) * T::recip(sin<S>(half));

    Mat4<S> r = mat4_zero<S>();
    r(0, 0) = f * T::recip(aspect);
    r(1, 1) = f;
    r(2, 2) = (z_far + z_near) * T::recip(z_near - z_far);
    r(2, 3) = (T::from_int(2) * z_far * z_near) * T::recip(z_near - z_far);
    r(3, 2) = -T::one();
    return r;
}

// NDC -> pixels. Não é matriz porque o eixo Y inverte de sentido: em NDC o +Y
// aponta para cima, no framebuffer a linha 0 é o topo. Manter isso explícito
// numa função evita o erro clássico de imagem espelhada na vertical.
//
// z é repassado inalterado, em NDC: é o valor que o z-buffer vai comparar.
template <class S>
constexpr Vec3<S> to_screen(const Vec3<S>& ndc, int width, int height) noexcept {
    using T       = ScalarTraits<S>;
    const S half  = T::half();
    const S w_    = T::from_int(width);
    const S h_    = T::from_int(height);
    return {(ndc.x + T::one()) * half * w_, (T::one() - ndc.y) * half * h_, ndc.z};
}

}  // namespace e3d

// e3d/core/camera.hpp — parâmetros de câmera e a matriz composta do pipeline.
//
// Componente invariável da engine: não é fator do experimento, é mantido
// idêntico em todas as 32 configurações (documento, §4.2 e §4.5.3).
#pragma once

#include "e3d/math/angle.hpp"
#include "e3d/math/mat.hpp"
#include "e3d/math/transform.hpp"
#include "e3d/math/vec.hpp"

namespace e3d {

template <class S>
struct Camera {
    Vec3<S> eye{};
    Vec3<S> center{};
    Vec3<S> up{};
    Angle   fov    = angle_from_degrees(60.0);
    S       aspect = ScalarTraits<S>::one();
    S       z_near = ScalarTraits<S>::one();
    S       z_far  = ScalarTraits<S>::from_int(100);

    Mat4<S> view() const noexcept { return look_at(eye, center, up); }
    Mat4<S> projection() const noexcept { return perspective<S>(fov, aspect, z_near, z_far); }

    // Documento, eq. 13 (eq:composta) — M = P * V * M_model.
    //
    // Compor as três antes de tocar em qualquer vértice, e não aplicar uma a uma,
    // troca três transformações por vértice por uma. Numa esfera de 400
    // triângulos isso são ~800 multiplicações matriz-vetor economizadas por
    // quadro — a composição em si custa duas multiplicações de matriz, uma vez.
    Mat4<S> mvp(const Mat4<S>& model) const noexcept { return projection() * view() * model; }
};

// Câmera orbitando o alvo a uma distância fixa, parametrizada pelo NÚMERO DO
// QUADRO e nunca pelo relógio.
//
// É o requisito R8 do plano (documento, §4.6): a trajetória precisa ser idêntica
// entre execuções, senão duas configurações do experimento veriam cenas
// diferentes e a comparação perderia sentido. Amarrar a animação ao tempo real
// — o reflexo natural num viewer — inviabilizaria a medição.
template <class S>
Camera<S> orbit_camera(int frame, S radius, S height, Angle per_frame, S aspect) noexcept {
    const Angle a = static_cast<Angle>(static_cast<unsigned>(frame) *
                                       static_cast<unsigned>(per_frame));
    Camera<S>   c;
    c.eye    = {radius * sin<S>(a), height, radius * cos<S>(a)};
    c.center = {ScalarTraits<S>::zero(), ScalarTraits<S>::zero(), ScalarTraits<S>::zero()};
    c.up     = {ScalarTraits<S>::zero(), ScalarTraits<S>::one(), ScalarTraits<S>::zero()};
    c.aspect = aspect;
    return c;
}

}  // namespace e3d

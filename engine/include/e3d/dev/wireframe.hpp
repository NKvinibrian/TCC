// e3d/dev/wireframe.hpp — desenha uma malha em arame.
//
// Utilitário de depuração, não parte do experimento. Serve ao portão de aceite
// da F2: se o cubo gira com as proporções certas, sem faces de trás e sem
// explodir ao cruzar o plano near, então estágio de vértices, culling, recorte,
// projeção e viewport estão todos coerentes entre si. É bem mais fácil ver isso
// em arame do que em superfícies preenchidas, onde um erro de orientação some
// atrás da própria geometria.
#pragma once

#include "e3d/core/framebuffer.hpp"
#include "e3d/core/mesh.hpp"
#include "e3d/pipeline/geometry.hpp"
#include "e3d/raster/line.hpp"

namespace e3d::dev {

// Ferramentas de depuração não iluminam: intensidade neutra.
template <class S>
inline constexpr S kSemLuz[3] = {ScalarTraits<S>::one(), ScalarTraits<S>::one(),
                                    ScalarTraits<S>::one()};

// `scratch` é do chamador e precisa de mesh.vertex_count posições: o núcleo não
// aloca (R4). O mesmo buffer serve a todos os quadros.
template <class S, bool kCull>
void draw_wireframe(Framebuffer& fb, const MeshView<S>& mesh, const Mat4<S>& modelview,
                    const Mat4<S>& projection, int screen_w, int screen_h,
                    CameraVertex<S>* scratch, Color color, GeometryStats& stats) noexcept {
    transform_vertices(mesh, modelview, scratch);

    for (std::uint16_t t = 0; t < mesh.triangle_count; ++t) {
        const CameraVertex<S>& a = scratch[mesh.index(t, 0)];
        const CameraVertex<S>& b = scratch[mesh.index(t, 1)];
        const CameraVertex<S>& c = scratch[mesh.index(t, 2)];

        ScreenTri<S> out[2];
        const int    n =
            process_triangle<S, kCull>(a, b, c, kSemLuz<S>, projection, screen_w, screen_h,
                                       out, stats);

        for (int i = 0; i < n; ++i) {
            int x[3], y[3];
            for (int k = 0; k < 3; ++k) {
                x[k] = ScalarTraits<S>::to_int(out[i].pos[k].x);
                y[k] = ScalarTraits<S>::to_int(out[i].pos[k].y);
            }
            draw_line(fb, x[0], y[0], x[1], y[1], color, screen_h);
            draw_line(fb, x[1], y[1], x[2], y[2], color, screen_h);
            draw_line(fb, x[2], y[2], x[0], y[0], color, screen_h);
        }
    }
}

}  // namespace e3d::dev

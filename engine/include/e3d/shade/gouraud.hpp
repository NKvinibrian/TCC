// e3d/shade/gouraud.hpp — sombreamento de Gouraud.
//
// Documento, §2.3.2: a eq. 2 é avaliada nos vértices e o resultado é
// interpolado linearmente ao longo da superfície. Uma avaliação por vértice, no
// estágio de vértices (renderer.hpp), mais a interpolação de um escalar por
// pixel — por multiplicações, com o recíproco da área calculado por triângulo.
//
// O QUE É INTERPOLADO É A INTENSIDADE, NÃO A COR. Interpolar as três componentes
// de cor custaria o triplo por pixel e daria o mesmo resultado, já que todas
// escalam pelo mesmo fator — o material é constante no triângulo. É essa a
// escolha que mantém Gouraud viável no alvo (§2.3.4).
//
// Para que a interpolação produza superfícies aparentemente curvas, as normais
// dos vértices precisam representar a curvatura da superfície, e não a do
// triângulo plano (§2.3.2). Em modelos cujas faces devem permanecer planas, como
// o cubo, mantém-se a normal por face — e aí Gouraud coincide com o plano, que é
// exatamente o que os testes verificam.
#pragma once

#include <cstdint>

#include "e3d/core/color.hpp"
#include "e3d/raster/sink.hpp"
#include "e3d/raster/tri.hpp"

namespace e3d {

template <class S>
struct GouraudShader {
    static constexpr const char* name() noexcept { return "gouraud"; }

    // Iluminação avaliada por vértice, não por face.
    static constexpr bool kPerVertex = true;

    Color base = 0;

    void begin(const RasterTri<S>&) noexcept {}

    inline Color shade(const RasterTri<S>& t, const std::int32_t w[3]) const noexcept {
        S b[3];
        barycentric(t, w, b);
        const S i = t.intensity[0] * b[0] + t.intensity[1] * b[1] + t.intensity[2] * b[2];
        const int q = ScalarTraits<S>::to_int(i * ScalarTraits<S>::from_int(256));
        return modulate(base, q < 0 ? 0 : q);
    }
};

}  // namespace e3d

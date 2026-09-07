// e3d/shade/flat.hpp — sombreamento plano.
//
// Documento, §2.3.1: uma avaliação da eq. 2 por triângulo, no centróide e com a
// normal da face; o resultado colore todos os pixels. Custo mínimo, resultado
// visualmente facetado — cada triângulo vira uma região de cor uniforme, com
// descontinuidade evidente nas arestas.
//
// A avaliação em si acontece no renderizador (begin_frame), que é onde as
// posições e normais em espaço de câmera existem. Aqui fica só o consumo: a
// intensidade já chega pronta nos três vértices, todas iguais.
#pragma once

#include <cstdint>

#include "e3d/core/color.hpp"
#include "e3d/raster/tri.hpp"

namespace e3d {

template <class S>
struct FlatShader {
    static constexpr const char* name() noexcept { return "flat"; }

    // Uma avaliação por TRIÂNGULO. O renderizador consulta isto para decidir
    // onde avaliar a equação de iluminação.
    static constexpr bool kPerVertex = false;

    Color base = 0;  // cor do material, definida por triângulo

    void begin(const RasterTri<S>& t) noexcept {
        // Modulação feita UMA vez, aqui. Fazê-la em shade() repetiria três
        // multiplicações por pixel para um valor que não muda.
        cor_ = modulate(base, quantize(t.intensity[0]));
    }

    // Os valores de aresta são ignorados: nada é interpolado. É a diferença de
    // custo por pixel que o experimento compara com Gouraud.
    inline Color shade(const RasterTri<S>&, const std::int32_t[3]) const noexcept {
        return cor_;
    }

    // Intensidade contínua -> 0..256, o formato que modulate() consome.
    static int quantize(S i) noexcept {
        const int q = ScalarTraits<S>::to_int(i * ScalarTraits<S>::from_int(256));
        return q < 0 ? 0 : q;  // o teto fica com a saturação por canal
    }

private:
    Color cor_ = 0;
};

}  // namespace e3d

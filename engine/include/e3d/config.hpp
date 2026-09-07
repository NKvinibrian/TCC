// e3d/config.hpp — a configuração da engine: um ponto do desenho fatorial.
//
// Documento, §4.5.1: cinco fatores de dois níveis, 32 combinações. Cada
// combinação é um BINÁRIO DISTINTO (§4.7), e é por isso que a seleção é feita
// por template e por macro de compilação, nunca por desvio em tempo de execução:
//
//   - o laço interno não contém `if` de configuração (R5);
//   - o binário não contém código das variantes não escolhidas (R3);
//   - as políticas são inlinadas e o compilador funde rasterização,
//     visibilidade e sombreamento num único laço.
//
// As macros vêm do CMake. O default reproduz a configuração de referência usada
// como base de comparação nos testes diferenciais.
#pragma once

#include "e3d/math/scalar.hpp"
#include "e3d/raster/edge_function.hpp"
#include "e3d/raster/scanline.hpp"
#include "e3d/shade/flat.hpp"
#include "e3d/shade/gouraud.hpp"
#include "e3d/visibility/paint_order.hpp"
#include "e3d/visibility/z_buffer.hpp"

// ---- Fator 1: aritmética (float | fx16) -------------------------------------
#ifndef E3D_SCALAR
#define E3D_SCALAR float
#endif

// ---- Fator 2: rasterização (EdgeFunctionRaster | ScanlineRaster) ------------
#ifndef E3D_RASTER
#define E3D_RASTER ::e3d::EdgeFunctionRaster
#endif

// ---- Fator 3: visibilidade (PaintOrder | ZBuffer) --------------------------
#ifndef E3D_VISIBILITY
#define E3D_VISIBILITY ::e3d::ZBuffer
#endif

// ---- Fator 4: sombreamento (FlatShader | GouraudShader) --------------------
#ifndef E3D_SHADER
#define E3D_SHADER ::e3d::FlatShader
#endif

// ---- Fator 5: backface culling ---------------------------------------------
#ifndef E3D_CULL
#define E3D_CULL true
#endif

// ---- Variável de controle: altura da banda ---------------------------------
// Não é fator do experimento (documento, §4.5.3). Igual à altura da tela recai
// no caso de quadro inteiro.
#ifndef E3D_BAND_H
#define E3D_BAND_H 40
#endif

namespace e3d {

struct Config {
    using Scalar     = E3D_SCALAR;
    using Raster     = E3D_RASTER;
    using Visibility = E3D_VISIBILITY;
    using Shader     = E3D_SHADER<E3D_SCALAR>;

    static constexpr bool kBackfaceCull = E3D_CULL;
    static constexpr int  kBandHeight   = E3D_BAND_H;

    // Identificação legível, para o CSV do harness (F8).
    static constexpr const char* raster_name() noexcept { return Raster::name(); }
    static constexpr const char* visibility_name() noexcept { return Visibility::name(); }
    static constexpr const char* shader_name() noexcept { return Shader::name(); }
    static constexpr const char* scalar_name() noexcept { return ScalarTraits<Scalar>::name(); }
};

}  // namespace e3d

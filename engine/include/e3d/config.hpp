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

// fixed.hpp entra aqui, e não só onde fx16 é usado, porque este arquivo é quem
// NOMEIA os níveis do fator "Aritmética": compilar com -D E3D_SCALAR=::e3d::fx16
// tem de bastar, sem exigir que cada app lembre de incluir o tipo antes.
#include "e3d/math/fixed.hpp"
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
// Não é fator do experimento (documento, §4.5.3), e é mantida igual nas 32
// configurações e nas 4 cenas. Igual à altura da tela recai no caso de quadro
// inteiro.
//
// O VALOR 16 SAI DE UM LIMITE DE LINKER, e a medição mostra que sai barato.
// O segmento estático do ESP32 (dram0_0_seg) tem 124.580 B, dos quais o runtime
// do Arduino já ocupa ~22 KB: restam 102.400 B para os buffers da engine. Na
// configuração mais pesada — cena-modelo com z-buffer — o custo é
//
//     2 x 320 x H x 2 B  (bandas, duplas por causa do DMA)
//   +     320 x H x 2 B  (z-buffer)
//   +            64.280  (vértices e triângulos da cena-modelo)
//
// que só cabe com H <= 19. Medido no host, sobre uma órbita completa da
// cena-modelo (512 quadros):
//
//     banda 240 (quadro inteiro)   0,170 ms    1,00x
//     banda  40                    0,106 ms    0,62x
//     banda  16                    0,113 ms    0,66x
//
// Duas leituras. A primeira: o quadro inteiro é o PIOR caso, não o melhor — a
// banda cabe na cache e o framebuffer de 150 KB não. A segunda: descer de 40
// para 16 custa 6,6% de tempo de desenho, em troca de 38 KB de SRAM. É o que
// torna a cena de ~1.000 triângulos viável no alvo.
#ifndef E3D_BAND_H
#define E3D_BAND_H 16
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

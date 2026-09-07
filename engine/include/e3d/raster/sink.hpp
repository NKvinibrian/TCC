// e3d/raster/sink.hpp — o destino dos fragmentos.
//
// O PADRÃO CENTRAL DA ENGINE (PLANO.md §4.2).
//
// O rasterizador não sabe o que é z-buffer nem o que é sombreamento. Ele varre a
// região do triângulo e chama sink.emit() nos pixels cobertos. O sink combina
// visibilidade e cor. Como tudo é template, o compilador funde as três camadas
// num único laço depois do inlining.
//
// A consequência que importa para o experimento: com paint order o teste de
// profundidade é `return true` e some inteiramente com -O2, então o binário do
// paint order não paga nada pela existência do z-buffer (R3). E os dois
// rasterizadores recebem exatamente o mesmo sink, de modo que a comparação entre
// eles não pode ser contaminada por diferença em outra etapa (R6).
//
// CONTRATO DO SINK
//   void emit(int x, int y, const std::int32_t w[3]) noexcept
//
// `w` são os três valores das funções de aresta no pixel, que o laço do
// rasterizador já tem em registrador. Passá-los custa nada e dá ao sink o que
// ele precisa para interpolar profundidade e atributos por coordenadas
// baricêntricas. Um sink que não use nenhum deles não paga por eles.
#pragma once

#include <cstdint>

#include "e3d/core/framebuffer.hpp"
#include "e3d/raster/tri.hpp"

namespace e3d {

// Coordenadas baricêntricas a partir dos valores de aresta.
//
// w_i / area2. O viés da regra top-left desloca os valores em no máximo 1
// subpixel, o que é irrelevante para interpolação de atributos mas
// significativo para cobertura — por isso ele vive no teste de cobertura e não
// aqui.
// Calculada como RAZÃO DE INTEIROS, não convertendo cada operando para escalar
// e depois dividindo. Os valores de aresta e a área dobrada chegam a 3e8 (ver o
// orçamento de bits em clip.hpp); em Q16.16, cuja faixa é +-32768, converter
// qualquer um dos dois estouraria. O quociente, esse sim, está em [0, 1].
template <class S>
inline void barycentric(const RasterTri<S>& t, const std::int32_t w[3], S out[3]) noexcept {
    for (int i = 0; i < 3; ++i) out[i] = ScalarTraits<S>::ratio(w[i] - t.bias[i], t.area2);
}

// Profundidade interpolada, em NDC. É o valor que o z-buffer (F4) compara.
template <class S>
inline S interpolate_depth(const RasterTri<S>& t, const std::int32_t w[3]) noexcept {
    S b[3];
    barycentric(t, w, b);
    return t.z[0] * b[0] + t.z[1] * b[1] + t.z[2] * b[2];
}

// Sink mínimo: cor chapada, sem teste de profundidade. É o paint order com
// sombreamento plano — a configuração mais barata das 32, e a base sobre a qual
// F4 e F5 acrescentam variantes.
template <class S>
struct SolidSink {
    Framebuffer* fb    = nullptr;
    Color        color = 0;

    void begin(const RasterTri<S>&) noexcept {}

    inline void emit(int x, int y, const std::int32_t[3]) noexcept { fb->plot(x, y, color); }
};

// Só conta fragmentos, sem escrever. Usado pelos testes para comparar a
// cobertura das duas variantes de rasterização sem passar por um framebuffer.
template <class S>
struct CountingSink {
    int count = 0;

    void begin(const RasterTri<S>&) noexcept {}
    inline void emit(int, int, const std::int32_t[3]) noexcept { ++count; }
};

}  // namespace e3d

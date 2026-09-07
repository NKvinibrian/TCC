// e3d/visibility/paint_order.hpp — algoritmo do pintor.
//
// Documento, §2.2.2. Os triângulos são ordenados do mais distante ao mais
// próximo e desenhados nessa ordem; os da frente sobrescrevem os de trás
// naturalmente, como um pintor que pinta o fundo antes do primeiro plano.
//
// A ASSIMETRIA EM RELAÇÃO AO Z-BUFFER
// As duas variantes do fator "Visibilidade" não são intercambiáveis no mesmo
// ponto do pipeline, e é isso que o experimento compara:
//
//   paint order   custo por QUADRO   ordenação O(n log n) dos triângulos
//                 custo por pixel    nenhum
//                 memória            nenhuma além do framebuffer
//
//   z-buffer      custo por quadro   limpar o buffer
//                 custo por pixel    uma leitura, uma comparação, uma escrita
//                 memória            2 bytes por pixel
//
// Por isso a política declara `kNeedsSort` e um teste de fragmento: o
// renderizador consulta a primeira para decidir se ordena, e o sink usa a
// segunda. Com paint order o teste é `return true` e desaparece do binário com
// -O2, de modo que essa configuração não paga nada pela existência da outra (R3).
//
// LIMITAÇÕES ACEITAS E MEDIDAS, não escondidas: interpenetração e ciclos de
// oclusão não têm ordenação back-to-front válida (documento, §2.2.2 e §4.6). A
// cena composta existe justamente para produzi-los e quantificá-los.
#pragma once

#include <cstdint>

#include "e3d/core/depth.hpp"

namespace e3d {

struct PaintOrder {
    static constexpr const char* name() noexcept { return "paint"; }

    // O renderizador ordena os triângulos por profundidade de centróide.
    static constexpr bool kNeedsSort = true;
    // Nenhum teste por pixel: o sink nem calcula a profundidade interpolada.
    static constexpr bool kDepthTest = false;

    // Estado por banda: nenhum.
    struct Buffer {
        void attach(Depth*, int, int, int) noexcept {}
        void clear() noexcept {}
        static constexpr std::size_t bytes_per_pixel() noexcept { return 0; }

        inline bool test_and_write(int, int, Depth) noexcept { return true; }
    };
};

}  // namespace e3d

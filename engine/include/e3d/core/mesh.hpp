// e3d/core/mesh.hpp — geometria indexada.
//
// MeshView não é dona de nada: aponta para arrays `const` que, no ESP32, ficam
// em flash mapeada e não custam um byte de SRAM (documento, §4.3 — cenas
// embarcadas no binário, sem sistema de arquivos em tempo de execução).
//
// Indexada, e não uma lista solta de triângulos, por dois motivos: metade da
// memória, e o estágio de vértices transforma cada vértice UMA vez em vez de
// uma vez por triângulo que o compartilha.
#pragma once

#include <cstdint>

#include "e3d/math/vec.hpp"

namespace e3d {

template <class S>
struct Vertex {
    Vec3<S> pos;
    Vec3<S> normal;
};

template <class S>
struct MeshView {
    const Vertex<S>*     vertices       = nullptr;
    const std::uint16_t* indices        = nullptr;  // 3 por triângulo
    std::uint16_t        vertex_count   = 0;
    std::uint16_t        triangle_count = 0;

    constexpr std::uint16_t index(int tri, int corner) const noexcept {
        return indices[tri * 3 + corner];
    }
    constexpr const Vertex<S>& vertex(int tri, int corner) const noexcept {
        return vertices[index(tri, corner)];
    }
};

// Vértice depois do estágio de vértices, em ESPAÇO DE CÂMERA.
//
// Câmera e não clip space de propósito: o backface culling opera aqui, antes da
// projeção, e é isso que faz a otimização valer a pena — o triângulo descartado
// nunca paga o custo de ser projetado (documento, §2.7.3).
template <class S>
struct CameraVertex {
    Vec3<S> pos;
    Vec3<S> normal;
};

}  // namespace e3d

// e3d/scenes/registry.hpp — as quatro cenas-teste do experimento.
//
// O documento (§4.6) fixa quatro cenas e exige que "a câmera percorra uma
// trajetória pré-definida idêntica em todas as combinações de fatores". Este
// arquivo é essa definição, em um único lugar: malha, trajetória de câmera,
// rotação do modelo e paleta. Host e alvo consomem daqui.
//
// A trajetória em um lugar só não é organização, é validade: se o viewer do
// host e o binário de medição descrevessem a mesma cena com números
// ligeiramente diferentes, a diferença apareceria como efeito de fator (R6).
//
// A SELEÇÃO É EM TEMPO DE COMPILAÇÃO, como a dos cinco fatores: os contadores
// de vértices e triângulos precisam ser constantes para dimensionar os arrays
// estáticos do alvo (R4). O acesso por valor (`mesh_of`, `camera_of`) existe só
// para o viewer, onde trocar de cena por argumento é conveniente e ninguém está
// medindo nada.
#pragma once

#include <cstdint>

#include "e3d/core/camera.hpp"
#include "e3d/core/color.hpp"
#include "e3d/core/mesh.hpp"
#include "e3d/dev/shapes.hpp"
#include "e3d/math/transform.hpp"
#include "e3d/scenes/teapot.hpp"

// Cena selecionada quando o binário é o de medição. 0=cubo 1=esfera 2=modelo
// 3=composta, na mesma ordem em que o documento (§4.6) as enumera.
#ifndef E3D_SCENE
#define E3D_SCENE 0
#endif

namespace e3d::scenes {

enum class Id : std::uint8_t { kCubo = 0, kEsfera = 1, kModelo = 2, kComposta = 3 };

inline constexpr int kSceneCount = 4;
inline constexpr Id  kSelected   = static_cast<Id>(E3D_SCENE);

// Velocidade angular da órbita, em unidades de ângulo binário por quadro. Igual
// nas quatro cenas: a trajetória é variável de controle, não fator.
//
// 128 e não "0,7 graus" por uma razão que importa à medição: 65536/128 = 512
// exatamente, então a órbita FECHA em 512 quadros, sem resto. A janela de coleta
// do harness é essa volta inteira, de modo que toda configuração é medida sobre
// exatamente a mesma trajetória completa — e a média de tempo por quadro não
// depende de onde a janela começou. Com 0,7 graus (127 unidades) a volta levaria
// 516,03 quadros e cada configuração pararia num ponto diferente da órbita.
inline constexpr Angle kOrbitStep   = 128;  // 0,703125 graus por quadro
inline constexpr int   kOrbitFrames = 512;  // uma volta completa

template <class S, Id kId>
struct Scene;

// Paleta comum. Cores separadas em matiz para que uma troca de ordem entre dois
// objetos seja inconfundível na comparação de imagens.
inline Color palette(int i) noexcept {
    static constexpr Color kPal[6] = {rgb(220, 80, 70),   rgb(90, 190, 120), rgb(80, 130, 220),
                                      rgb(230, 180, 70),  rgb(180, 100, 210), rgb(70, 200, 200)};
    return kPal[i % 6];
}


// --- Cena 1: cubo. 12 triângulos, o baseline mínimo. -------------------------
template <class S>
struct Scene<S, Id::kCubo> {
    static constexpr const char* name() noexcept { return "cubo"; }
    static constexpr int         kVertices  = 24;
    static constexpr int         kTriangles = 12;
    static constexpr float       kRadius    = 5.0f;
    static constexpr float       kHeight    = 1.8f;
    // O cubo gira em torno de si: parado, a órbita mostraria sempre a mesma
    // face e o backface culling nunca mudaria de veredito.
    static constexpr bool kSpin = true;

    static constexpr dev::CubeData<S> kData = dev::make_cube<S>(ScalarTraits<S>::one());
    static constexpr MeshView<S>      mesh() noexcept { return dev::view_of(kData); }

    // Uma cor por face do cubo (dois triângulos cada).
    static Color color(int face) noexcept { return palette((face / 2) % 6); }
};

// --- Cena 2: esfera. ~400 triângulos, mede o custo da ordenação. -------------
template <class S>
struct Scene<S, Id::kEsfera> {
    static constexpr const char* name() noexcept { return "esfera"; }
    static constexpr int         kVertices  = dev::kSphereVerts;
    static constexpr int         kTriangles = dev::kSphereTris;
    static constexpr float       kRadius    = 4.5f;
    static constexpr float       kHeight    = 1.2f;
    static constexpr bool        kSpin      = false;  // a órbita já a revela inteira

    static constexpr dev::SphereData<S> kData =
        dev::make_sphere<S>(ScalarTraits<S>::from_float(1.3f));
    static constexpr MeshView<S> mesh() noexcept { return dev::view_of(kData); }

    // Material único: é a cena onde o fator "Sombreamento" é julgado a olho, e
    // uma paleta por face confundiria a facetação com a cor.
    static Color color(int) noexcept { return rgb(210, 205, 195); }
};

// --- Cena 3: modelo. Bule de Newell, ~1.000 triângulos. ---------------------
template <class S>
struct Scene<S, Id::kModelo> {
    static constexpr const char* name() noexcept { return "modelo"; }
    static constexpr int         kVertices  = teapot::kVertexCount;
    static constexpr int         kTriangles = teapot::kTriangleCount;
    // O bule sai do conversor com esfera envolvente de raio 1.
    static constexpr float kRadius = 2.2f;
    static constexpr float kHeight = 0.7f;
    static constexpr bool  kSpin   = false;

    static constexpr teapot::Data<S> kData = teapot::make<S>();
    static constexpr MeshView<S>     mesh() noexcept { return teapot::view_of(kData); }

    static Color color(int) noexcept { return rgb(205, 170, 120); }
};

// --- Cena 4: composta. Quatro cubos com sobreposição parcial. ---------------
template <class S>
struct Scene<S, Id::kComposta> {
    static constexpr const char* name() noexcept { return "composta"; }
    static constexpr int         kVertices  = 24 * 4;
    static constexpr int         kTriangles = 12 * 4;
    static constexpr float       kRadius    = 8.0f;
    static constexpr float       kHeight    = 1.8f;
    static constexpr bool        kSpin      = false;  // a órbita muda a ordem de oclusão

    static constexpr dev::SceneData<S> kData = dev::make_composite<S>();
    static constexpr MeshView<S>       mesh() noexcept { return dev::view_of(kData); }

    // Uma cor por objeto (12 triângulos cada): é o que torna visível qual cubo
    // ficou na frente quando o algoritmo do pintor erra.
    static Color color(int face) noexcept { return palette((face / 12) % 6); }
};

// Trajetória da câmera. Função do NÚMERO DO QUADRO, nunca do relógio (R8).
template <class S, Id kId>
Camera<S> camera(int frame, S aspect) noexcept {
    using T = ScalarTraits<S>;
    return orbit_camera<S>(frame, T::from_float(Scene<S, kId>::kRadius),
                           T::from_float(Scene<S, kId>::kHeight),
                           kOrbitStep, aspect);
}

// Matriz de modelo. Só o cubo gira; nas demais a órbita da câmera já cobre a
// variação de orientação, e girar as duas coisas tornaria a cena difícil de ler.
template <class S, Id kId>
Mat4<S> model(int frame) noexcept {
    using T = ScalarTraits<S>;
    const Vec3<S> zero{T::zero(), T::zero(), T::zero()};
    const Vec3<S> um{T::one(), T::one(), T::one()};
    if constexpr (Scene<S, kId>::kSpin) {
        return model_matrix<S>(zero, static_cast<Angle>(frame * 137),
                               static_cast<Angle>(frame * 211), 0, um);
    } else {
        return model_matrix<S>(zero, 0, 0, 0, um);
    }
}

// --- Acesso por valor, para o viewer ----------------------------------------
//
// Cada `case` instancia o mesmo template acima: os dois caminhos não podem
// divergir porque só existe uma definição de cada cena.
#define E3D_SCENE_SWITCH(id, expr)                     \
    switch (id) {                                      \
        case Id::kEsfera:   return expr(Id::kEsfera);   \
        case Id::kModelo:   return expr(Id::kModelo);   \
        case Id::kComposta: return expr(Id::kComposta); \
        default:            return expr(Id::kCubo);     \
    }

template <class S>
MeshView<S> mesh_of(Id id) noexcept {
#define E3D_M(i) (Scene<S, i>::mesh())
    E3D_SCENE_SWITCH(id, E3D_M)
#undef E3D_M
}

template <class S>
Camera<S> camera_of(Id id, int frame, S aspect) noexcept {
#define E3D_C(i) (camera<S, i>(frame, aspect))
    E3D_SCENE_SWITCH(id, E3D_C)
#undef E3D_C
}

template <class S>
Mat4<S> model_of(Id id, int frame) noexcept {
#define E3D_MM(i) (model<S, i>(frame))
    E3D_SCENE_SWITCH(id, E3D_MM)
#undef E3D_MM
}

inline const char* name_of(Id id) noexcept {
    switch (id) {
        case Id::kEsfera:   return "esfera";
        case Id::kModelo:   return "modelo";
        case Id::kComposta: return "composta";
        default:            return "cubo";
    }
}

template <class S>
Color color_of(Id id, int face) noexcept {
#define E3D_CO(i) (Scene<S, i>::color(face))
    E3D_SCENE_SWITCH(id, E3D_CO)
#undef E3D_CO
}

#undef E3D_SCENE_SWITCH

}  // namespace e3d::scenes

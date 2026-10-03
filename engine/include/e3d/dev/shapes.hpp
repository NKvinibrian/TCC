// e3d/dev/shapes.hpp — malhas de teste geradas em tempo de compilação.
//
// Provisório. As cenas do experimento vêm de OBJ convertido por
// tools/obj2header.py (documento, §4.3); este cubo existe para dar ao pipeline
// algo concreto para desenhar antes disso, e para servir de caso de teste com
// geometria conferível à mão.
//
// `constexpr`: os dados nascem no binário, em .rodata. No ESP32 isso é flash
// mapeada — zero SRAM.
#pragma once

#include <cstdint>

#include "e3d/core/mesh.hpp"
#include "e3d/math/angle.hpp"

namespace e3d::dev {

// Converte um sinal (-1, 0, +1) na coordenada correspondente.
//
// EXISTE POR CAUSA DE UM LIMITE DO COMPILADOR DO ALVO, e vale explicar. As
// malhas abaixo eram descritas por arrays locais de `Vec3<S>` dentro de funções
// `constexpr`. O clang aceita; o GCC 8.4 do toolchain Xtensa recusa ler um
// elemento de array local de tipo CLASSE durante avaliação constexpr:
//
//   error: accessing value of '* & p' through a 'Vec3<fx16>' glvalue
//          in a constant expression
//
// O erro só aparece com S = fx16, que é classe — com `float` os mesmos arrays
// passam, o que fez o problema ficar invisível até a primeira compilação de
// ponto fixo PARA O ALVO. Descrever a geometria por tabelas de tipo fundamental
// e converter aqui passa nos dois compiladores, mantém tudo em .rodata e produz
// exatamente os mesmos vértices.
template <class S>
constexpr S from_sign(int sinal, S magnitude) noexcept {
    return sinal > 0 ? magnitude : (sinal < 0 ? -magnitude : ScalarTraits<S>::zero());
}


// 24 vértices e não 8: cada face precisa da própria normal para que as faces do
// cubo permaneçam planas sob sombreamento de Gouraud (documento, §2.3.2 —
// "em modelos cujas faces devem permanecer planas, mantém-se a normal por
// triângulo"). Compartilhar os 8 cantos daria normais médias e arredondaria as
// quinas, que é o oposto do pretendido num cubo.
template <class S>
struct CubeData {
    Vertex<S>     vertices[24];
    std::uint16_t indices[36];
};

template <class S>
constexpr CubeData<S> make_cube(S half) noexcept {
    const S h = half;
    const S o = ScalarTraits<S>::one();

    CubeData<S> d{};

    // Seis faces, cada uma com 4 vértices em sentido anti-horário vistos DE
    // FORA — a convenção que faz face_normal() apontar para fora e o backface
    // culling funcionar sem sinal invertido. Tabelas de sinal, e não de Vec3:
    // ver from_sign() acima.
    constexpr signed char kN[6][3] = {{0, 0, 1},  {0, 0, -1}, {1, 0, 0},
                                      {-1, 0, 0}, {0, 1, 0},  {0, -1, 0}};

    constexpr signed char kP[6][4][3] = {
        // +Z (frente)
        {{-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}},
        // -Z (trás)
        {{1, -1, -1}, {-1, -1, -1}, {-1, 1, -1}, {1, 1, -1}},
        // +X (direita)
        {{1, -1, 1}, {1, -1, -1}, {1, 1, -1}, {1, 1, 1}},
        // -X (esquerda)
        {{-1, -1, -1}, {-1, -1, 1}, {-1, 1, 1}, {-1, 1, -1}},
        // +Y (topo)
        {{-1, 1, 1}, {1, 1, 1}, {1, 1, -1}, {-1, 1, -1}},
        // -Y (base)
        {{-1, -1, -1}, {1, -1, -1}, {1, -1, 1}, {-1, -1, 1}},
    };

    for (int f = 0; f < 6; ++f) {
        for (int v = 0; v < 4; ++v) {
            d.vertices[f * 4 + v] = Vertex<S>{
                {from_sign<S>(kP[f][v][0], h), from_sign<S>(kP[f][v][1], h),
                 from_sign<S>(kP[f][v][2], h)},
                {from_sign<S>(kN[f][0], o), from_sign<S>(kN[f][1], o),
                 from_sign<S>(kN[f][2], o)}};
        }
        // Quadrilátero -> dois triângulos, mantendo o sentido anti-horário.
        const std::uint16_t base = static_cast<std::uint16_t>(f * 4);
        d.indices[f * 6 + 0]     = base;
        d.indices[f * 6 + 1]     = static_cast<std::uint16_t>(base + 1);
        d.indices[f * 6 + 2]     = static_cast<std::uint16_t>(base + 2);
        d.indices[f * 6 + 3]     = base;
        d.indices[f * 6 + 4]     = static_cast<std::uint16_t>(base + 2);
        d.indices[f * 6 + 5]     = static_cast<std::uint16_t>(base + 3);
    }
    return d;
}

template <class S>
constexpr MeshView<S> view_of(const CubeData<S>& d) noexcept {
    return MeshView<S>{d.vertices, d.indices, 24, 12};
}

// ---------------------------------------------------------------------------
// INTERPENETRAÇÃO — a primeira das duas falhas do algoritmo do pintor.
//
// Documento, §2.2.2: o algoritmo falha em "triângulos que se intersectam ou que
// formam ciclos de oclusão". São dois casos DISTINTOS, e esta cena produz o
// primeiro: triângulos que se atravessam. Nenhuma ordem de desenho por triângulo
// inteiro pode acertar, porque a resposta correta varia dentro de um mesmo
// triângulo — parte dele está à frente e parte atrás do vizinho.
//
// O ciclo de oclusão propriamente dito, da Figura 6, está mais abaixo.
//
// As cenas estão aqui, e não escondidas atrás de uma ressalva no texto, porque o
// documento decidiu tratar esses casos como OBJETO DE AVALIAÇÃO: "em vez de
// descartá-las de antemão, este trabalho trata a ocorrência e o impacto desses
// casos como objeto de avaliação experimental" (§2.2.2). Para medir o artefato é
// preciso conseguir produzi-lo sob demanda.
// ---------------------------------------------------------------------------
template <class S>
struct CycleData {
    Vertex<S>     vertices[9];
    std::uint16_t indices[9];
};

template <class S>
constexpr CycleData<S> make_interpenetration() noexcept {
    CycleData<S> d{};
    const S z = ScalarTraits<S>::zero();
    const S o = ScalarTraits<S>::one();

    // Coordenadas escolhidas para que, girando 120 graus, cada lâmina cruze a
    // seguinte: a ponta larga fica à frente (z maior) e a estreita atrás.
    const Vec3<S> base[3][3] = {
        {{-o - o, -o, o}, {o + o, -o, -o}, {z, o + o, z}},
        {{o, -o - o, o}, {-o, o + o, -o}, {o + o, z, z}},
        {{o, o + o, o}, {-o, -o - o, -o}, {-o - o, z, z}},
    };

    for (int t = 0; t < 3; ++t) {
        Vec3<S> n = cross(base[t][1] - base[t][0], base[t][2] - base[t][0]);
        for (int v = 0; v < 3; ++v) {
            d.vertices[t * 3 + v] = Vertex<S>{base[t][v], n};
            d.indices[t * 3 + v]  = static_cast<std::uint16_t>(t * 3 + v);
        }
    }
    return d;
}

template <class S>
constexpr MeshView<S> view_of(const CycleData<S>& d) noexcept {
    return MeshView<S>{d.vertices, d.indices, 9, 3};
}

// ---------------------------------------------------------------------------
// CICLO DE OCLUSÃO — a segunda falha, e a da Figura 6 do documento.
//
// Três lâminas dispostas como os lados de um triângulo, cada uma inclinada em
// profundidade de modo que, no canto onde encosta na seguinte, esteja à frente
// dela: A à frente de B, B à frente de C, C à frente de A.
//
// Diferente da interpenetração, aqui as lâminas NÃO se atravessam — em cada
// canto estão separadas em z. Ainda assim não existe ordem back-to-front válida,
// porque a relação "está à frente de" é cíclica.
//
// A construção deixa isso aritmeticamente evidente: cada lâmina vai de z = 0 na
// ponta inicial a z = 1 na final, então TODAS TÊM O MESMO Z DE CENTRÓIDE. O
// critério de ordenação do algoritmo do pintor (§2.2.2) não tem sequer como
// desempatá-las — a ordem resultante depende do algoritmo de ordenação, não da
// geometria.
// ---------------------------------------------------------------------------
template <class S>
struct OcclusionCycleData {
    Vertex<S>     vertices[12];  // 3 lâminas x 4 cantos
    std::uint16_t indices[18];   // 3 lâminas x 2 triângulos
};

template <class S>
constexpr OcclusionCycleData<S> make_occlusion_cycle() noexcept {
    using T = ScalarTraits<S>;
    OcclusionCycleData<S> d{};

    const S raio = T::from_int(2);
    const S meia = T::from_float(0.42f);  // meia largura da lâmina
    const S ext  = T::from_float(1.1f);   // quanto passa do canto, criando a sobreposição
    const S z0   = T::zero();
    const S z1   = T::one();

    // Cantos de um triângulo equilátero e, para cada aresta, a direção ao longo
    // dela e a normal no plano. Ângulos exatos evitam a raiz quadrada de
    // normalize(), que não é constexpr.
    const Angle canto[3]  = {angle_from_degrees(90.0), angle_from_degrees(210.0),
                             angle_from_degrees(330.0)};
    const Angle normal[3] = {angle_from_degrees(150.0), angle_from_degrees(270.0),
                             angle_from_degrees(30.0)};

    for (int i = 0; i < 3; ++i) {
        const int j = (i + 1) % 3;

        const Vec3<S> ini{raio * cos<S>(canto[i]), raio * sin<S>(canto[i]), z0};
        const Vec3<S> fim{raio * cos<S>(canto[j]), raio * sin<S>(canto[j]), z0};

        const Angle   ad = static_cast<Angle>(normal[i] + kAngle90);
        const Vec3<S> dir{cos<S>(ad), sin<S>(ad), T::zero()};
        const Vec3<S> perp{cos<S>(normal[i]), sin<S>(normal[i]), T::zero()};

        // Ponta inicial em z = 0, ponta final em z = 1, estendida além do canto
        // para sobrepor a lâmina seguinte.
        const Vec3<S> p0{ini.x + perp.x * meia, ini.y + perp.y * meia, z0};
        const Vec3<S> p1{ini.x - perp.x * meia, ini.y - perp.y * meia, z0};
        const Vec3<S> fe{fim.x + dir.x * ext, fim.y + dir.y * ext, z1};
        const Vec3<S> p2{fe.x - perp.x * meia, fe.y - perp.y * meia, z1};
        const Vec3<S> p3{fe.x + perp.x * meia, fe.y + perp.y * meia, z1};

        // Ordem anti-horária vista de +Z.
        const Vec3<S> quad[4] = {p0, p3, p2, p1};
        const Vec3<S> n       = cross(quad[1] - quad[0], quad[2] - quad[0]);

        for (int v = 0; v < 4; ++v) d.vertices[i * 4 + v] = Vertex<S>{quad[v], n};

        const std::uint16_t base = static_cast<std::uint16_t>(i * 4);
        d.indices[i * 6 + 0]     = base;
        d.indices[i * 6 + 1]     = static_cast<std::uint16_t>(base + 1);
        d.indices[i * 6 + 2]     = static_cast<std::uint16_t>(base + 2);
        d.indices[i * 6 + 3]     = base;
        d.indices[i * 6 + 4]     = static_cast<std::uint16_t>(base + 2);
        d.indices[i * 6 + 5]     = static_cast<std::uint16_t>(base + 3);
    }
    return d;
}

template <class S>
constexpr MeshView<S> view_of(const OcclusionCycleData<S>& d) noexcept {
    return MeshView<S>{d.vertices, d.indices, 12, 6};
}

// ---------------------------------------------------------------------------
// ESFERA — a cena que distingue sombreamento plano de Gouraud.
//
// Documento, §4.6, cena 2: ~400 triângulos. Aqui por paralelos e meridianos, e
// não por icosaedro subdividido como o texto exemplifica: a subdivisão exige
// normalizar vetores, e std::sqrt não é constexpr em C++17 — a malha teria de
// ser construída em tempo de execução, ocupando SRAM no alvo em vez de flash.
// Por paralelos, cada vértice sai direto da tabela trigonométrica, e a malha
// inteira nasce em .rodata. As cenas definitivas virão de OBJ (§4.3).
//
// A propriedade que importa para a F5: as normais dos vértices são a PRÓPRIA
// POSIÇÃO na esfera unitária, ou seja representam a curvatura da superfície e
// não a do triângulo plano. É a condição que o documento (§2.3.2) aponta para
// que a interpolação de Gouraud produza superfícies aparentemente curvas.
// ---------------------------------------------------------------------------
inline constexpr int kSphereRings   = 12;  // divisões de latitude
inline constexpr int kSphereSectors = 18;  // divisões de longitude
inline constexpr int kSphereVerts   = (kSphereRings + 1) * kSphereSectors;
// Polos são triângulos, o resto são quadriláteros: 2*(R-2)*S + 2*S.
inline constexpr int kSphereTris    = 2 * (kSphereRings - 2) * kSphereSectors + 2 * kSphereSectors;

template <class S>
struct SphereData {
    Vertex<S>     vertices[kSphereVerts];
    std::uint16_t indices[kSphereTris * 3];
};

template <class S>
constexpr SphereData<S> make_sphere(S raio) noexcept {
    SphereData<S> d{};

    for (int i = 0; i <= kSphereRings; ++i) {
        // Latitude de 0 (polo norte) a 180 graus (polo sul).
        const Angle theta = static_cast<Angle>((kAngle180 * i) / kSphereRings);
        const S     st    = sin<S>(theta);
        const S     ct    = cos<S>(theta);
        for (int j = 0; j < kSphereSectors; ++j) {
            const Angle phi = static_cast<Angle>((65536u * static_cast<unsigned>(j)) /
                                                 kSphereSectors);
            const Vec3<S> n{st * cos<S>(phi), ct, st * sin<S>(phi)};
            d.vertices[i * kSphereSectors + j] =
                Vertex<S>{{n.x * raio, n.y * raio, n.z * raio}, n};
        }
    }

    int k = 0;
    for (int i = 0; i < kSphereRings; ++i) {
        for (int j = 0; j < kSphereSectors; ++j) {
            const int jn = (j + 1) % kSphereSectors;  // fecha o meridiano
            const std::uint16_t a = static_cast<std::uint16_t>(i * kSphereSectors + j);
            const std::uint16_t b = static_cast<std::uint16_t>(i * kSphereSectors + jn);
            const std::uint16_t c = static_cast<std::uint16_t>((i + 1) * kSphereSectors + jn);
            const std::uint16_t e = static_cast<std::uint16_t>((i + 1) * kSphereSectors + j);

            // Na primeira e na última faixa um dos triângulos do quadrilátero
            // degeneraria no polo; só o outro é emitido.
            if (i != 0) {
                d.indices[k++] = a;
                d.indices[k++] = b;
                d.indices[k++] = c;
            }
            if (i != kSphereRings - 1) {
                d.indices[k++] = a;
                d.indices[k++] = c;
                d.indices[k++] = e;
            }
        }
    }
    return d;
}

template <class S>
constexpr MeshView<S> view_of(const SphereData<S>& d) noexcept {
    return MeshView<S>{d.vertices, d.indices, kSphereVerts, kSphereTris};
}

// ---------------------------------------------------------------------------
// CENA COMPOSTA — vários cubos com sobreposição parcial (documento, §4.6, cena 4).
//
// Objetos que se sobrepõem sem se interpenetrar: o caso em que a ordenação por
// centróide ainda funciona, mas fica sensível à disposição. Serve de contraponto
// ao ciclo de oclusão acima.
// ---------------------------------------------------------------------------
template <class S>
struct SceneData {
    Vertex<S>     vertices[24 * 4];
    std::uint16_t indices[36 * 4];
};

template <class S>
constexpr SceneData<S> make_composite() noexcept {
    SceneData<S> d{};

    // Quatro cubos em profundidades diferentes, deslocados no plano da tela.
    // Deslocamentos em inteiros, pelo mesmo motivo do cubo (ver from_sign).
    constexpr signed char kOff[4][3] = {{-1, 0, 1}, {1, 0, -1}, {0, 1, 0}, {0, -1, 2}};

    constexpr auto cube = make_cube<S>(ScalarTraits<S>::from_float(0.75f));

    for (int c = 0; c < 4; ++c) {
        const Vec3<S> offset{ScalarTraits<S>::from_int(kOff[c][0]),
                             ScalarTraits<S>::from_int(kOff[c][1]),
                             ScalarTraits<S>::from_int(kOff[c][2])};
        for (int v = 0; v < 24; ++v) {
            d.vertices[c * 24 + v].pos    = cube.vertices[v].pos + offset;
            d.vertices[c * 24 + v].normal = cube.vertices[v].normal;
        }
        for (int i = 0; i < 36; ++i)
            d.indices[c * 36 + i] =
                static_cast<std::uint16_t>(cube.indices[i] + c * 24);
    }
    return d;
}

template <class S>
constexpr MeshView<S> view_of(const SceneData<S>& d) noexcept {
    return MeshView<S>{d.vertices, d.indices, 24 * 4, 12 * 4};
}

}  // namespace e3d::dev

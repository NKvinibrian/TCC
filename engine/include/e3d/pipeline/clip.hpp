// e3d/pipeline/clip.hpp — recorte em clip space.
//
// DOIS PLANOS DE NATUREZA DIFERENTE
//
// 1. NEAR — obrigatório por correção. Vértices atrás da câmera têm w <= 0, e a
//    divisão perspectiva por um w nulo ou negativo não produz um triângulo
//    grande demais: produz um triângulo espelhado do outro lado da tela. Não há
//    conserto depois da divisão.
//
// 2. BANDA DE GUARDA (as quatro laterais) — obrigatório por FAIXA NUMÉRICA, não
//    por correção geométrica. Um triângulo que sai pelos lados poderia ser
//    resolvido por scissor no rasterizador, que é mais barato. O problema é que
//    um vértice logo à frente do plano near projeta em coordenadas de tela
//    enormes, e a função de aresta (F3) multiplica diferenças dessas
//    coordenadas: sem limite, o produto estoura int32 em silêncio.
//
//    ORÇAMENTO DE BITS, com k = 3 em NDC e tela de 320x240:
//      x de tela  em [-320, 640]  -> Q28.4: |x| <= 10240  (~2^13,3)
//      y de tela  em [-240, 480]  -> Q28.4: |y| <=  7680
//      diferenças de coordenada          <= 2 * 10240 = 20480
//      produto da função de aresta       <= 20480 * 15360 = 3,1e8
//      limite de int32                       2,1e9  -> folga de 6,7x
//
//    É esta conta que autoriza o laço interno do rasterizador a ser int32 puro,
//    sem int64 e sem saturação, no processador de 32 bits do alvo.
//
// As cinco laterais + near são aplicadas por Sutherland-Hodgman sequencial, mas
// só quando necessário: o caso comum é o triângulo já estar inteiramente dentro,
// e aí o teste custa três comparações e o recorte é pulado.
#pragma once

#include "e3d/math/scalar.hpp"
#include "e3d/math/vec.hpp"

namespace e3d {

// Vértice em clip space com os atributos que precisam ser interpolados quando o
// recorte cria vértices novos. Acrescentar cor depois é acrescentar um campo
// aqui e uma linha em lerp().
//
// A NORMAL NÃO ESTÁ AQUI, e a ausência é deliberada: as duas variantes de
// sombreamento do experimento (§4.2) avaliam a eq. 2 no estágio de vértices e
// interpolam INTENSIDADE, nunca a normal. Só o sombreamento de Phong precisaria
// da normal por pixel, e ele está fora do escopo. Carregá-la custaria três
// interpolações por vértice criado aqui e 36 bytes por triângulo no buffer de
// tela — o que, na cena de ~1.000 triângulos, é a diferença entre caber e não
// caber na SRAM do ESP32.
template <class S>
struct ClipVertex {
    Vec4<S> pos;        // clip space
    // Intensidade luminosa já avaliada. A iluminação acontece no estágio de
    // vértices, nunca por pixel: tanto o sombreamento plano quanto o de Gouraud
    // avaliam a eq. 2 por triângulo ou por vértice (documento, §2.3), e o que
    // varia por pixel é apenas a interpolação. Carregá-la como atributo é o que
    // faz o recorte no near produzir vértices novos já iluminados — sem isso,
    // apareceria uma descontinuidade na aresta de corte.
    S       intensity;
};

// Fator da banda de guarda em NDC. Ver o orçamento de bits no topo do arquivo.
template <class S>
constexpr S guard_band() noexcept {
    return ScalarTraits<S>::from_int(3);
}

// Um triângulo recortado por 5 planos tem no máximo 3 + 5 = 8 vértices.
inline constexpr int kMaxClipVertices = 8;

template <class S>
constexpr ClipVertex<S> lerp(const ClipVertex<S>& a, const ClipVertex<S>& b, S t) noexcept {
    return ClipVertex<S>{
        {a.pos.x + (b.pos.x - a.pos.x) * t, a.pos.y + (b.pos.y - a.pos.y) * t,
         a.pos.z + (b.pos.z - a.pos.z) * t, a.pos.w + (b.pos.w - a.pos.w) * t},
        a.intensity + (b.intensity - a.intensity) * t};
}

// Distâncias com sinal aos planos. Positivo = dentro.
template <class S>
constexpr S near_distance(const ClipVertex<S>& v) noexcept {
    return v.pos.z + v.pos.w;
}

// Identificação dos planos laterais, para o recorte genérico.
enum class Plane { Near, Left, Right, Bottom, Top };

template <class S>
constexpr S plane_distance(const ClipVertex<S>& v, Plane p, S guard) noexcept {
    switch (p) {
        case Plane::Near:   return v.pos.z + v.pos.w;
        case Plane::Left:   return guard * v.pos.w + v.pos.x;
        case Plane::Right:  return guard * v.pos.w - v.pos.x;
        case Plane::Bottom: return guard * v.pos.w + v.pos.y;
        default:            return guard * v.pos.w - v.pos.y;  // Top
    }
}

// Sutherland-Hodgman contra um plano. `out` precisa de n+1 posições.
template <class S>
int clip_against(const ClipVertex<S>* in, int n, ClipVertex<S>* out, Plane p, S guard) noexcept {
    using T      = ScalarTraits<S>;
    const S zero = T::zero();

    int count = 0;
    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        const S   di = plane_distance(in[i], p, guard);
        const S   dj = plane_distance(in[j], p, guard);
        const bool inside_i = di > zero;
        const bool inside_j = dj > zero;

        if (inside_i) out[count++] = in[i];

        if (inside_i != inside_j) {
            // t = di / (di - dj). O denominador nunca é zero: os sinais diferem.
            //
            // Divisão direta, não multiplicação pelo recíproco: t está em [0, 1],
            // mas 1/(di-dj) é ilimitado quando as duas distâncias são próximas —
            // e em Q16.16 isso estoura antes de a multiplicação trazer o valor
            // de volta para a faixa.
            const S t     = T::div(di, di - dj);
            out[count++]  = lerp(in[i], in[j], t);
        }
    }
    return count;
}

// Recorte contra o plano near apenas. Mantido separado porque é o único
// obrigatório por correção, e os testes o exercitam isoladamente.
//
// Devolve a contagem de vértices do polígono resultante (0, 3 ou 4).
template <class S>
int clip_near(const ClipVertex<S> in[3], ClipVertex<S> out[4]) noexcept {
    return clip_against(in, 3, out, Plane::Near, guard_band<S>());
}

// Recorte completo: near seguido das quatro laterais da banda de guarda.
//
// Atalho do caso comum: se o triângulo inteiro já está dentro de todos os
// planos, nada é recortado. Numa cena típica isso vale para a esmagadora
// maioria dos triângulos, e o custo se reduz a 15 comparações.
//
// `out` precisa de kMaxClipVertices posições. Devolve 0 ou n >= 3.
template <class S>
int clip_polygon(const ClipVertex<S> in[3], ClipVertex<S>* out) noexcept {
    const S    guard  = guard_band<S>();
    const S    zero   = ScalarTraits<S>::zero();
    const Plane planes[5] = {Plane::Near, Plane::Left, Plane::Right, Plane::Bottom, Plane::Top};

    bool dentro = true;
    for (int p = 0; p < 5 && dentro; ++p)
        for (int i = 0; i < 3; ++i)
            if (!(plane_distance(in[i], planes[p], guard) > zero)) {
                dentro = false;
                break;
            }

    if (dentro) {
        out[0] = in[0];
        out[1] = in[1];
        out[2] = in[2];
        return 3;
    }

    ClipVertex<S> buf[2][kMaxClipVertices];
    int           n   = 3;
    int           cur = 0;
    for (int i = 0; i < 3; ++i) buf[0][i] = in[i];

    for (int p = 0; p < 5; ++p) {
        n = clip_against(buf[cur], n, buf[1 - cur], planes[p], guard);
        cur = 1 - cur;
        if (n < 3) return 0;
    }

    for (int i = 0; i < n; ++i) out[i] = buf[cur][i];
    return n;
}

}  // namespace e3d

// e3d/shade/light.hpp — modelo de iluminação.
//
// Documento, §2.3.1 e eq. 2:
//
//   I_P = I_A + soma_i I_i [ max(0, N . L_i) + max(0, R_i . V)^s ]
//
// A operação max(0, .) é necessária porque produtos escalares negativos
// correspondem a ângulos maiores que 90 graus — a fonte está atrás da superfície
// ou o reflexo aponta para fora da câmera.
//
// TUDO EM ESPAÇO DE CÂMERA. As normais já chegam transformadas do estágio de
// vértices, o observador está na origem, e o vetor de visão sai de graça:
// V = normalize(-P). Iluminar em espaço de mundo exigiria transformar as luzes
// ou desfazer a transformação das normais, e nenhuma das duas coisas é de graça.
//
// LUZES DIRECIONAIS. L é constante para toda a cena, o que elimina uma subtração
// e uma normalização por ponto avaliado. Para as cenas-teste — objetos isolados
// sob iluminação de estúdio — é a escolha certa; luz pontual entraria como um
// segundo tipo, não como substituição.
#pragma once

#include "e3d/math/scalar.hpp"
#include "e3d/math/vec.hpp"

namespace e3d {

inline constexpr int kMaxLights = 2;

template <class S>
struct DirectionalLight {
    Vec3<S> dir{};        // direção PARA a luz, já normalizada
    S       intensity{};  // contribuição desta fonte
};

template <class S>
struct Lighting {
    S                   ambient{};
    DirectionalLight<S> lights[kMaxLights]{};
    int                 count     = 0;
    // Expoente de shininess. Inteiro para que a potência saia por
    // multiplicações sucessivas, sem powf() — que no alvo custaria uma chamada
    // a expf e logf por avaliação. Zero desliga a componente especular.
    int                 shininess = 0;
};

namespace detail {

// x^n por exponenciação binária: log2(n) multiplicações em vez de n.
template <class S>
constexpr S ipow(S x, int n) noexcept {
    S r = ScalarTraits<S>::one();
    while (n > 0) {
        if (n & 1) r = r * x;
        x = x * x;
        n >>= 1;
    }
    return r;
}

}  // namespace detail

// Avalia a eq. 2 num ponto. `p` e `n` em espaço de câmera; `n` normalizada.
//
// O resultado NÃO é limitado a 1: a soma de ambiente, difusa e especular pode
// passar disso, e é o estágio de modulação de cor que satura. Limitar aqui
// escureceria realces que a saturação por canal preservaria.
template <class S>
S illuminate(const Lighting<S>& L, const Vec3<S>& p, const Vec3<S>& n) noexcept {
    using T      = ScalarTraits<S>;
    const S zero = T::zero();
    S       total = L.ambient;

    // Vetor de visão: da superfície para o observador, que está na origem.
    const Vec3<S> v = normalize(Vec3<S>{-p.x, -p.y, -p.z});

    for (int i = 0; i < L.count; ++i) {
        const Vec3<S>& l  = L.lights[i].dir;
        const S        nl = dot(n, l);
        if (nl <= zero) continue;  // fonte atrás da superfície

        S contrib = nl;  // componente difusa

        if (L.shininess > 0) {
            // R = 2(N.L)N - L, a reflexão de L em torno de N.
            const S       dois = T::from_int(2);
            const Vec3<S> r{dois * nl * n.x - l.x, dois * nl * n.y - l.y,
                            dois * nl * n.z - l.z};
            const S       rv = dot(r, v);
            if (rv > zero) contrib = contrib + detail::ipow(rv, L.shininess);
        }

        total = total + L.lights[i].intensity * contrib;
    }
    return total;
}

// Iluminação neutra: ambiente 1,0 e nenhuma fonte. Toda superfície recebe
// intensidade exatamente 1, e a modulação de cor vira identidade.
//
// Existe para os testes que exercitam GEOMETRIA ou VISIBILIDADE e não querem a
// iluminação como variável. Um Lighting{} zerado pareceria servir e não serve:
// ambiente zero pinta tudo de preto, e o teste passaria a comparar imagens
// pretas entre si — verde, e vazio.
template <class S>
constexpr Lighting<S> neutral_lighting() noexcept {
    Lighting<S> l{};
    l.ambient = ScalarTraits<S>::one();
    l.count   = 0;
    return l;
}

// Iluminação padrão das cenas de desenvolvimento: uma luz principal vinda de
// cima e da direita do observador, mais um preenchimento fraco do lado oposto
// para que as faces em sombra não fiquem chapadas de ambiente.
template <class S>
Lighting<S> default_lighting() noexcept {
    using T = ScalarTraits<S>;
    Lighting<S> l;
    l.ambient   = T::from_float(0.18f);
    l.count     = 2;
    l.shininess = 16;
    l.lights[0] = {normalize(Vec3<S>{T::from_float(0.4f), T::from_float(0.7f),
                                     T::from_float(0.6f)}),
                   T::from_float(0.85f)};
    l.lights[1] = {normalize(Vec3<S>{T::from_float(-0.5f), T::from_float(-0.2f),
                                     T::from_float(0.4f)}),
                   T::from_float(0.25f)};
    return l;
}

}  // namespace e3d

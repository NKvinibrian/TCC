// e3d/dev/checksum.hpp — soma de verificação do quadro.
//
// PARA QUE SERVE. A premissa central do projeto é que a engine não sabe onde
// está rodando: o mesmo código, os mesmos dados, o mesmo resultado, seja num
// MacBook ou num ESP32. Isso é uma AFIRMAÇÃO VERIFICÁVEL, e este arquivo é o que
// a verifica — calcula o CRC-32 do quadro renderizado, e host e alvo imprimem o
// número. Se baterem, os dois produziram exatamente os mesmos 76.800 pixels.
//
// O QUE ESPERAR DE CADA ARITMÉTICA:
//
//   Q16.16   IGUALDADE EXATA, e é obrigatório. Toda a aritmética é inteira, e
//            inteiro de 32 bits é inteiro de 32 bits em qualquer arquitetura.
//            Divergência aqui é bug, não tolerância numérica.
//   float    igualdade PROVÁVEL, não garantida. Os dois são IEEE 754 de precisão
//            simples, mas o compilador pode contrair `a*b + c` numa instrução
//            fundida com arredondamento único (o Xtensa tem MADD.S, o arm64 tem
//            FMADD) e a contração é decidida por back-end. Uma divergência aqui
//            não indica erro de lógica; indica arredondamento diferente, e o
//            tamanho da diferença é o que interessa.
//
// Não entra em nenhuma medição: o cálculo custa ~77 mil bytes por quadro, e o
// binário de medição não o contém.
#pragma once

#include <cstddef>
#include <cstdint>

#include "e3d/core/color.hpp"

namespace e3d::dev {

// CRC-32 IEEE, polinômio refletido 0xEDB88320. Implementação sem tabela: a
// tabela custaria 1 KB de .rodata para acelerar algo que não é medido.
class Crc32 {
public:
    void update(std::uint8_t b) noexcept {
        c_ ^= b;
        for (int i = 0; i < 8; ++i) c_ = (c_ >> 1) ^ (0xEDB88320u & (~((c_ & 1u) - 1u)));
    }

    // Cada pixel entra como dois bytes, byte menos significativo primeiro.
    // Fixar a ordem aqui é o que torna o número comparável entre arquiteturas,
    // em vez de depender do endianness de cada uma.
    void update(const Color* px, std::size_t n) noexcept {
        for (std::size_t i = 0; i < n; ++i) {
            update(static_cast<std::uint8_t>(px[i] & 0xFF));
            update(static_cast<std::uint8_t>((px[i] >> 8) & 0xFF));
        }
    }

    std::uint32_t value() const noexcept { return c_ ^ 0xFFFFFFFFu; }

private:
    std::uint32_t c_ = 0xFFFFFFFFu;
};

}  // namespace e3d::dev

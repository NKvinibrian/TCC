// e3d/core/assert.hpp — asserções que desaparecem no binário de release.
//
// O núcleo da engine não pode incluir <cassert> nem <cstdio>: no ESP32 isso
// arrasta formatação de string para o binário, e o tamanho do binário é uma
// das métricas do experimento (R3). A falha é reportada por uma função que
// cada backend implementa como achar melhor.
#pragma once

namespace e3d::detail {

// Implementada uma vez por plataforma (src/assert.cpp no host).
[[noreturn]] void assert_fail(const char* expr, const char* file, int line) noexcept;

}  // namespace e3d::detail

#if defined(E3D_DEBUG) && E3D_DEBUG
#define E3D_ASSERT(expr)                                                  \
    (static_cast<bool>(expr) ? void(0)                                    \
                             : ::e3d::detail::assert_fail(#expr, __FILE__, __LINE__))
#else
#define E3D_ASSERT(expr) ((void)0)
#endif

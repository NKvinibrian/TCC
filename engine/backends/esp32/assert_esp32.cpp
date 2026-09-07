// Implementação de e3d::detail::assert_fail para o alvo.
//
// Separada da versão de host porque o núcleo não pode arrastar <cstdio> para o
// binário do ESP32 — o tamanho do binário é métrica do experimento (R3). Aqui a
// falha vai para a UART e o dispositivo reinicia, que é o comportamento útil
// quando não há depurador acoplado.
//
// Só existe em builds de debug: com E3D_DEBUG desligado, E3D_ASSERT compila para
// nada e esta função nunca é chamada.
#include <esp_system.h>
#include <stdio.h>

#include "e3d/core/assert.hpp"

namespace e3d::detail {

[[noreturn]] void assert_fail(const char* expr, const char* file, int line) noexcept {
    printf("\ne3d: assercao falhou: %s\n  em %s:%d\n", expr, file, line);
    fflush(stdout);
    esp_restart();
}

}  // namespace e3d::detail

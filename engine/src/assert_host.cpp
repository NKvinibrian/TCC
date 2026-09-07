// Implementação de e3d::detail::assert_fail para builds de host.
// O ESP32 terá a sua (backends/esp32/), que loga pela UART e reinicia — por isso
// a função é declarada no núcleo e definida por plataforma, em vez de o núcleo
// arrastar <cstdio> para o binário do alvo.
#include <cstdio>
#include <cstdlib>

#include "e3d/core/assert.hpp"

namespace e3d::detail {

[[noreturn]] void assert_fail(const char* expr, const char* file, int line) noexcept {
    std::fprintf(stderr, "e3d: asserção falhou: %s\n  em %s:%d\n", expr, file, line);
    std::abort();
}

}  // namespace e3d::detail

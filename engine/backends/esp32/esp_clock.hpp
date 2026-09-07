// backends/esp32/esp_clock.hpp — relógio do alvo.
//
// esp_timer_get_time() devolve microssegundos desde o boot, a partir de um
// temporizador de hardware de 64 bits. É a fonte que o documento (§4.3) indica:
// "os temporizadores internos do microcontrolador medem o tempo de cada quadro".
//
// Microssegundos importam: o orçamento é 33 ms por quadro, e medir em
// milissegundos daria dois dígitos significativos — insuficiente para separar
// variantes cuja diferença é de poucos por cento.
#pragma once

#include <esp_timer.h>

#include "e3d/hal/clock.hpp"

namespace e3d::esp32 {

class EspClock final : public hal::IClock {
public:
    std::uint64_t micros() const noexcept override {
        return static_cast<std::uint64_t>(esp_timer_get_time());
    }
};

}  // namespace e3d::esp32

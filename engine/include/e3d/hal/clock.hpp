// e3d/hal/clock.hpp — tempo monotônico em microssegundos.
//
// Microssegundos e não milissegundos porque o orçamento por quadro é 33 ms:
// medir em ms daria 2 dígitos significativos, insuficiente para separar
// variantes cuja diferença é de poucos por cento. No ESP32 isto vira
// esp_timer_get_time(), que já é us.
#pragma once

#include <cstdint>

namespace e3d::hal {

class IClock {
public:
    virtual ~IClock() = default;
    virtual std::uint64_t micros() const noexcept = 0;
};

}  // namespace e3d::hal

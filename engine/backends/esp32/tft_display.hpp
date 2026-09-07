// backends/esp32/tft_display.hpp — saída para o painel ST7789 via TFT_eSPI.
//
// É a terceira implementação de hal::IDisplay, e a única que roda no alvo do
// experimento. O núcleo da engine não sabe que ela existe: as mesmas cenas, o
// mesmo laço de bandas e os mesmos 139 testes valem aqui e no viewer SDL.
//
// POR QUE TFT_eSPI E NÃO esp_lcd
// O documento (§4.3) diz "C/C++ sobre o ESP-IDF". Arduino-ESP32 É um componente
// do ESP-IDF: o toolchain é o mesmo GCC, a gravação é o mesmo esptool, e
// esp_timer_get_time() e heap_caps_get_info() — as duas fontes de instrumentação
// que o §4.3 e o §4.5.2 citam — funcionam identicamente. O que muda é a camada
// de conveniência por cima.
//
// A escolha é de RISCO, não de preferência: este painel, nestes pinos, a 80 MHz,
// já está comprovadamente funcionando com esta biblioteca. Trocar por esp_lcd
// antes de ter a engine rodando no hardware seria assumir uma integração nova no
// caminho crítico. O custo a pagar é o runtime do Arduino somado ao binário, o
// que afeta o valor ABSOLUTO da métrica 4 (tamanho do binário) mas não as
// comparações entre configurações, que é o que o experimento usa. Esse custo
// será medido; se pesar, um segundo backend sobre esp_lcd entra sem tocar no
// núcleo — que é justamente o que a HAL existe para permitir.
#pragma once

#include <TFT_eSPI.h>

#include "e3d/hal/display.hpp"

namespace e3d::esp32 {

class TftDisplay final : public hal::IDisplay {
public:
    // `dma` liga a transferência assíncrona. Requer que o chamador use dois
    // buffers de banda alternados (BandBuffers com dois ponteiros): present()
    // retorna antes de a transferência terminar, e reescrever o buffer em uso
    // corromperia o que está no barramento.
    void open(std::int16_t w, std::int16_t h, bool dma) {
        w_   = w;
        h_   = h;
        dma_ = dma;
        tft_.init();
        tft_.setRotation(1);  // paisagem: o painel é 240x320 nativo
        tft_.fillScreen(TFT_BLACK);
        if (dma_) {
            tft_.initDMA();
            tft_.startWrite();  // mantém CS baixo entre as bandas
        }
    }

    hal::DisplayInfo info() const noexcept override { return {w_, h_}; }

    // Uma transferência SPI por banda. A 80 MHz, uma banda de 40 linhas são
    // 25.600 bytes = 2,56 ms; o quadro inteiro, 15,4 ms.
    //
    // MEDIDO NO ALVO, caminho bloqueante: 18,03 ms de apresentação contra
    // 15,82 ms de rasterização. As duas parcelas são quase idênticas, o que faz
    // da sobreposição por DMA o ganho mais barato disponível — o quadro passa de
    // (desenho + transferência) para max(desenho, transferência).
    //
    // Com DMA, `present` enfileira e retorna; a espera acontece na banda
    // seguinte e, para a última, em end_frame(). Enquanto o barramento trabalha,
    // a CPU rasteriza a próxima banda no outro buffer.
    void present(const Color* px, std::int16_t y0, std::int16_t h) noexcept override {
        if (dma_) {
            tft_.dmaWait();  // a transferência ANTERIOR precisa ter terminado
            tft_.pushImageDMA(0, y0, w_, h, const_cast<std::uint16_t*>(px));
        } else {
            tft_.pushImage(0, y0, w_, h, const_cast<std::uint16_t*>(px));
        }
    }

    // A última banda ainda pode estar no barramento quando o laço termina.
    void end_frame() noexcept override {
        if (dma_) tft_.dmaWait();
    }

private:
    TFT_eSPI     tft_{};
    std::int16_t w_   = 0;
    std::int16_t h_   = 0;
    bool         dma_ = false;
};

}  // namespace e3d::esp32

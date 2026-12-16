#include <Arduino.h>
#include "driver/spi_slave.h"
#include "esp_timer.h"
#include "HX711.h"

// Estrutura compactada (4 + 4 + 1 = 9 bytes)
typedef struct __attribute__((packed)) {
  uint32_t timestamp_us; // Timestamp alterado para microssegundos
  int32_t raw_value;
  uint8_t status;        // 1 = OK, 0 = Dado indisponível no ciclo
} SpiPayload;

// Pinos VSPI (SPI3) com Raspberry Pi
#define VSPI_MISO 19
#define VSPI_MOSI 23
#define VSPI_SCLK 18
#define VSPI_SS   4

// Pinos HX711
#define HX711_DOUT_PIN 27
#define HX711_SCK_PIN  26

HX711 scale;
SpiPayload tx_buffer;
SpiPayload rx_buffer;

// Handles do FreeRTOS e Timer
SemaphoreHandle_t xSemaforoTimer = NULL;
esp_timer_handle_t timerHX711;

// ISR disparada pelo Timer de Hardware
void IRAM_ATTR aoDispararTimer(void* arg) {
  BaseType_t xHigherPriorityTaskWoken = pdFALSE;
  xSemaphoreGiveFromISR(xSemaforoTimer, &xHigherPriorityTaskWoken);
  if (xHigherPriorityTaskWoken == pdTRUE) {
    portYIELD_FROM_ISR();
  }
}

// Trecho da Task no ESP32
void vTaskHX711ToSPI(void *pvParameters) {
  for (;;) {
    if (xSemaphoreTake(xSemaforoTimer, portMAX_DELAY) == pdTRUE) {
      
      // Captura o tempo exato em microssegundos no instante do disparo
      uint32_t tempo_atual = (uint32_t)esp_timer_get_time();
      tx_buffer.timestamp_us = tempo_atual;

      if (digitalRead(HX711_DOUT_PIN) == LOW) {
        tx_buffer.raw_value = scale.read();
        tx_buffer.status = 1;
      } else {
        tx_buffer.status = 0;
      }

      // Prepara a transação SPI Slave
      spi_slave_transaction_t t = {};
      t.length = sizeof(SpiPayload) * 8; // 72 bits (9 bytes)
      t.tx_buffer = &tx_buffer;
      t.rx_buffer = &rx_buffer;

      // Imprime na Serial para verificar se o ESP32 está a atualizar a variável
      Serial.printf("ESP32 SPI TX -> Time: %u us | Raw: %d\n", tx_buffer.timestamp_us, tx_buffer.raw_value);

      // Bloqueia até que o Raspberry Pi conclua a transferência de clock SPI
      esp_err_t ret = spi_slave_transmit(SPI3_HOST, &t, portMAX_DELAY);
    }
  }
}

void setup() {
  Serial.begin(115200);

  // 1. Inicialização do HX711
  scale.begin(HX711_DOUT_PIN, HX711_SCK_PIN);
  if (!scale.wait_ready_timeout(2000)) {
    Serial.println("Aviso: HX711 nao encontrado!");
  }

  // 2. Configuração do SPI Slave
  spi_bus_config_t buscfg = {};
  buscfg.mosi_io_num = VSPI_MOSI;
  buscfg.miso_io_num = VSPI_MISO;
  buscfg.sclk_io_num = VSPI_SCLK;
  buscfg.quadwp_io_num = -1;
  buscfg.quadhd_io_num = -1;

  spi_slave_interface_config_t slvcfg = {};
  slvcfg.mode = 0;
  slvcfg.spics_io_num = VSPI_SS;
  slvcfg.queue_size = 3;

  spi_slave_initialize(SPI3_HOST, &buscfg, &slvcfg, SPI_DMA_CH_AUTO);

  // 3. Criação do Semáforo
  xSemaforoTimer = xSemaphoreCreateBinary();

  if (xSemaforoTimer != NULL) {
    
    // 4. Configuração do Timer para a cadência desejada
    // 100.000 us = 10 SPS (100 ms) | 12.500 us = 80 SPS (12.5 ms)
    const esp_timer_create_args_t timer_args = {
      .callback = &aoDispararTimer,
      .name = "timer_hx"
    };
    esp_timer_create(&timer_args, &timerHX711);
    
    // Altere para 12500 se o seu HX711 estiver modificado para 80 SPS
    esp_timer_start_periodic(timerHX711, 12500); 

    // Criando a Task no Core 1
    xTaskCreatePinnedToCore(vTaskHX711ToSPI, "TaskHX_SPI", 4096, NULL, 2, NULL, 1);
  } else {
    Serial.println("Erro ao criar o semaforo do Timer!");
  }
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
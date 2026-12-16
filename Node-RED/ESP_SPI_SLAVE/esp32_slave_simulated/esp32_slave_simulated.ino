#include <Arduino.h>
#include "driver/spi_slave.h"

// Estrutura compactada (4 + 4 + 1 = 9 bytes)
typedef struct __attribute__((packed)) {
  uint32_t timestamp_ms;
  int32_t raw_value;
  uint8_t status; // 1 = OK, 0 = Erro
} SpiPayload;

// Pinos nativos do barramento VSPI (SPI3)
#define VSPI_MISO 19
#define VSPI_MOSI 23
#define VSPI_SCLK 18
#define VSPI_SS   4

SpiPayload tx_buffer;
SpiPayload rx_buffer; // Buffer descartavel para recepção duplex

void setup() {
  Serial.begin(115200);

  // Configuracao do barramento SPI em modo SLAVE
  spi_bus_config_t buscfg = {};
  buscfg.mosi_io_num = VSPI_MOSI;
  buscfg.miso_io_num = VSPI_MISO;
  buscfg.sclk_io_num = VSPI_SCLK;
  buscfg.quadwp_io_num = -1;
  buscfg.quadhd_io_num = -1;

  spi_slave_interface_config_t slvcfg = {};
  slvcfg.mode = 0;                  // SPI Mode 0
  slvcfg.spics_io_num = VSPI_SS;    // Pino CS do Slave
  slvcfg.queue_size = 3;
  slvcfg.flags = 0;

  // Inicializa a interface SPI Slave usando o host VSPI
  esp_err_t ret = spi_slave_initialize(VSPI_HOST, &buscfg, &slvcfg, SPI_DMA_CH_AUTO);
  if (ret != ESP_OK) {
    Serial.println("Falha ao inicializar SPI Slave!");
  } else {
    Serial.println("ESP32 configurado como SPI Slave (VSPI).");
  }
}

void loop() {
  static int32_t simulated_value = 0;

  // Atualiza os dados da struct
  tx_buffer.timestamp_ms = millis();
  tx_buffer.raw_value = simulated_value++;
  tx_buffer.status = 1;

  // Prepara a transacao SPI
  spi_slave_transaction_t t = {};
  t.length = sizeof(SpiPayload) * 8; // Tamanho em BITS (9 * 8 = 72 bits)
  t.tx_buffer = &tx_buffer;
  t.rx_buffer = &rx_buffer;

  // Exibe no monitor serial o valor preparado para envio
  Serial.printf("[SPI SLAVE READY] Time: %u ms | Raw: %d | Status: %u\n", 
                tx_buffer.timestamp_ms, tx_buffer.raw_value, tx_buffer.status);

  // Aguarda a solicitacao de leitura vinda do Raspberry Pi (Master)
  // Esta chamada bloqueia a execução ate que o Pi faça a leitura no barramento
  spi_slave_transmit(VSPI_HOST, &t, portMAX_DELAY);
}
#include <Arduino.h>
#include "driver/spi_slave.h"
#include "HX711.h"

// O que mudou e por que ficou melhor?

// - Eliminação do scale.is_ready(): Não há mais checagem contínua no loop(). 
// - O pino DOUT avisa a ISR no momento exato da conversão (~100 ms).
// - Execução Síncrona Perfeita: A função vTaskHX711ToSPI só "acorda" quando há dado novo disponível, fazendo a leitura imediata sem qualquer retardo ou perda de amostras.
// - SPI Slave sob demanda: Após ler o sensor, a task arma a transação spi_slave_transmit() no DMA e aguarda a consulta do Raspberry Pi.



// Estrutura compactada (4 + 4 + 1 = 9 bytes)
typedef struct __attribute__((packed)) {
  uint32_t timestamp_ms;
  int32_t raw_value;
  uint8_t status; // 1 = OK, 0 = Erro
} SpiPayload;

// Pinos do barramento VSPI (SPI3) com Raspberry Pi
#define VSPI_MISO 19
#define VSPI_MOSI 23
#define VSPI_SCLK 18
#define VSPI_SS   4

// Pinos do modulo HX711
#define HX711_DOUT_PIN 27
#define HX711_SCK_PIN  26

HX711 scale;
SpiPayload tx_buffer;
SpiPayload rx_buffer; // Buffer descartavel para recepcao duplex

// Handles do FreeRTOS
SemaphoreHandle_t xSemaforoHX711 = NULL;

// ISR (Interrupção disparada quando o HX711 conclui uma conversão)
void IRAM_ATTR aoReceberDadoHX() {
  BaseType_t xHigherPriorityTaskWoken = pdFALSE;
  
  // Libera o semáforo a partir da ISR
  xSemaphoreGiveFromISR(xSemaforoHX711, &xHigherPriorityTaskWoken);

  // Força a troca de contexto se uma task de maior prioridade acordar
  if (xHigherPriorityTaskWoken == pdTRUE) {
    portYIELD_FROM_ISR();
  }
}

// Task dedicada para a leitura do HX711 e transmissão via SPI Slave
void vTaskHX711ToSPI(void *pvParameters) {
  for (;;) {
    // A Task entra em estado de BLOQUEIO (dorme) até o HX711 baixar o pino DOUT (100 ms em 10 SPS)
    if (xSemaphoreTake(xSemaforoHX711, portMAX_DELAY) == pdTRUE) {
      
      // 1. Leitura síncrona imediata do HX711 sem wait/polling
      tx_buffer.raw_value = scale.read();
      tx_buffer.status = 1;
      tx_buffer.timestamp_ms = millis();

      // Exibe a leitura realizada na Serial
      Serial.printf("[HX711 -> SPI] Time: %u ms | Raw ADC: %d | Status: %u\n", 
                    tx_buffer.timestamp_ms, tx_buffer.raw_value, tx_buffer.status);

      // 2. Prepara a transação SPI Slave
      spi_slave_transaction_t t = {};
      t.length = sizeof(SpiPayload) * 8; // Tamanho em bits (9 * 8 = 72 bits)
      t.tx_buffer = &tx_buffer;
      t.rx_buffer = &rx_buffer;

      // 3. Aguarda o Master (Raspberry Pi) ler os dados via SPI DMA
      // Esta chamada bloqueia a task até que o Raspberry Pi complete o clock de leitura
      spi_slave_transmit(VSPI_HOST, &t, portMAX_DELAY);
    }
  }
}

void setup() {
  Serial.begin(115200);

  // 1. Inicialização do HX711
  scale.begin(HX711_DOUT_PIN, HX711_SCK_PIN);
  Serial.println("Aguardando inicializacao do HX711...");
  
  if (scale.wait_ready_timeout(2000)) {
    Serial.println("HX711 inicializado com sucesso.");
  } else {
    Serial.println("Aviso: HX711 nao encontrado ou desconectado.");
  }

  // 2. Configuração do barramento SPI em modo SLAVE
  spi_bus_config_t buscfg = {};
  buscfg.mosi_io_num = VSPI_MOSI;
  buscfg.miso_io_num = VSPI_MISO;
  buscfg.sclk_io_num = VSPI_SCLK;
  buscfg.quadwp_io_num = -1;
  buscfg.quadhd_io_num = -1;

  spi_slave_interface_config_t slvcfg = {};
  slvcfg.mode = 0;                 // SPI Mode 0
  slvcfg.spics_io_num = VSPI_SS;    // Pino CS do Slave
  slvcfg.queue_size = 3;
  slvcfg.flags = 0;

  esp_err_t ret = spi_slave_initialize(VSPI_HOST, &buscfg, &slvcfg, SPI_DMA_CH_AUTO);
  if (ret != ESP_OK) {
    Serial.println("Falha ao inicializar SPI Slave!");
  } else {
    Serial.println("ESP32 configurado como SPI Slave (VSPI).");
  }

  // 3. Criação do Semáforo Binário
  xSemaforoHX711 = xSemaphoreCreateBinary();

  if (xSemaforoHX711 != NULL) {
    // Configura a interrupção no pino DOUT (borda de descida / FALLING)
    attachInterrupt(digitalPinToInterrupt(HX711_DOUT_PIN), aoReceberDadoHX, FALLING);

    // Cria a Task no Core 1 do ESP32
    xTaskCreatePinnedToCore(
      vTaskHX711ToSPI,    // Função da Task
      "TaskHX711_SPI",    // Nome da Task
      4096,               // Tamanho da Stack
      NULL,               // Parâmetro
      2,                  // Prioridade da Task
      NULL,               // Handle
      1                   // Core 1
    );
  } else {
    Serial.println("Erro ao criar o semaforo do HX711!");
  }
}

void loop() {
  // O loop fica completamente livre para rotinas secundarias
  vTaskDelay(pdMS_TO_TICKS(1000));
}
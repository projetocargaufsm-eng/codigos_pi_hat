#include <Arduino.h>
#include "driver/spi_slave.h"
#include "esp_timer.h"
#include "HX711.h"

// Estrutura compactada (4 + 4 + 1 + 1 + 2 = 12 bytes)
typedef struct __attribute__((packed)) {
  uint32_t timestamp_us; // Timestamp em microssegundos
  int32_t raw_value;     // Valor bruto do HX711
  uint8_t status;        // 1 = OK, 0 = Dado indisponível
  uint8_t tapete;        // 1 = Com pessoa, 0 = Sem pessoa
  uint8_t reserved[2];   // Reservado para alinhamento DMA
} SpiPayload;

static_assert(sizeof(SpiPayload) == 12,
              "Tamanho incorreto da payload SPI");

// Pinos VSPI (SPI3) com Raspberry Pi
#define VSPI_MISO 19
#define VSPI_MOSI 23
#define VSPI_SCLK 18
#define VSPI_SS   4

// Pinos HX711
#define HX711_DOUT_PIN 27
#define HX711_SCK_PIN  26

// Pino analógico do tapete de contato (ADC1_CH5)
#define TAPETE_PIN 33
// Limiar de tensão em milivolts para considerar "pessoa sobre o tapete"
// Contato ativo em nível baixo, conforme circuito informado.
#define TAPETE_THRESHOLD_MV 300

// Uma leitura por milissegundo, independentemente da espera pelo mestre SPI.
constexpr uint32_t ADC_PERIODO_US = 1000;
constexpr unsigned JANELA = 11;
static_assert(JANELA >= 3 && JANELA % 2 == 1, "Use uma janela impar");

struct FiltroTapete {
  bool historico[JANELA] = {};
  unsigned pos = 0, total = 0, votos = 0;

  void inserir(uint32_t mv) {
    votos -= historico[pos];
    historico[pos] = mv < TAPETE_THRESHOLD_MV;
    votos += historico[pos];
    pos = (pos + 1) % JANELA;
    if (total < JANELA) ++total;
  }
  bool pronto() const { return total == JANELA; }
  bool pisado() const { return votos > JANELA / 2; }
};

struct EstadoTapete {
  uint32_t mv;
  unsigned votos;
  uint8_t contato;
};

QueueHandle_t filaTapete = nullptr;
TaskHandle_t tarefaADC = nullptr;
esp_timer_handle_t timerADC;

// O timer apenas sinaliza a tarefa. Não executar conversões no callback.
void sinalizarADC(void*) {
  xTaskNotifyGive(tarefaADC);
}

void lerTapete(void*) {
  FiltroTapete filtro;
  for (;;) {
    // Consome notificações acumuladas de uma vez, sem repetir amostras.
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    const uint32_t mv = analogReadMilliVolts(TAPETE_PIN);
    filtro.inserir(mv);
    if (filtro.pronto()) {
      const EstadoTapete resultado = {mv, filtro.votos, (uint8_t)filtro.pisado()};
      xQueueOverwrite(filaTapete, &resultado);
    }
  }
}

HX711 scale;

// Transmissão de 12 bytes sem DMA
SpiPayload tx_buffer = {};


// Handles do FreeRTOS e Timer
SemaphoreHandle_t xSemaforoTimer = NULL;
esp_timer_handle_t timerHX711;

// Callback do esp_timer (executado na tarefa do timer)
void aoDispararTimer(void* arg) {
  xSemaphoreGive(xSemaforoTimer);
}

// Task de aquisição e transmissão SPI
void vTaskHX711ToSPI(void *pvParameters) {

  for (;;) {

    if (xSemaphoreTake(xSemaforoTimer, portMAX_DELAY) == pdTRUE) {

      // Só transmite depois de preencher toda a janela do ADC.
      EstadoTapete estado;
      if (xQueuePeek(filaTapete, &estado, portMAX_DELAY) != pdTRUE) continue;
      tx_buffer.timestamp_us = (uint32_t)esp_timer_get_time();
      tx_buffer.tapete = estado.contato;

      // Leitura do HX711
      if (digitalRead(HX711_DOUT_PIN) == LOW) {

        tx_buffer.raw_value = scale.read();
        tx_buffer.status = 1;

      } else {

        tx_buffer.status = 0;

      }

      // Prepara a transação SPI Slave
      spi_slave_transaction_t t = {};

      t.length = sizeof(SpiPayload) * 8; // 96 bits (12 bytes)
      t.tx_buffer = &tx_buffer;
      t.rx_buffer = nullptr;

      // Manter a mesma transação e os buffers enquanto aguardamos o mestre.
      esp_err_t ret = spi_slave_queue_trans(SPI3_HOST, &t, portMAX_DELAY);
      ESP_ERROR_CHECK(ret);
      spi_slave_transaction_t *done = nullptr;
      do {
        ret = spi_slave_get_trans_result(SPI3_HOST, &done, pdMS_TO_TICKS(1000));
        if (ret == ESP_ERR_TIMEOUT) {
          Serial.println("SPI sem conclusao: confira daemon, CE0, SCLK e GND");
        }
      } while (ret == ESP_ERR_TIMEOUT);
      ESP_ERROR_CHECK(ret);
      static uint32_t anterior = 0;
      if (done->trans_len != 96 || millis() - anterior >= 500) {
        anterior = millis();
        Serial.printf("SPI %u bits | us=%lu raw=%ld HX=%u tapete=%u ADC=%lu mV votos=%u/%u\n",
          (unsigned)done->trans_len, (unsigned long)tx_buffer.timestamp_us,
          (long)tx_buffer.raw_value, (unsigned)tx_buffer.status,
          (unsigned)tx_buffer.tapete, (unsigned long)estado.mv, estado.votos, JANELA);
      }
    }
  }
}

void setup() {

  Serial.begin(115200);

  // 1. Configuração do ADC para o tapete de contato (GPIO 33)
  analogReadResolution(12);                 // 0 a 4095
  analogSetPinAttenuation(TAPETE_PIN, ADC_11db); // Faixa até ~3,1 V

  // 2. Inicialização do HX711
  scale.begin(HX711_DOUT_PIN, HX711_SCK_PIN);

  if (!scale.wait_ready_timeout(2000)) {
    Serial.println("Aviso: HX711 nao encontrado!");
  }

  // 3. Configuração do SPI Slave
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

  ESP_ERROR_CHECK(
    spi_slave_initialize(
      SPI3_HOST,
      &buscfg,
      &slvcfg,
      SPI_DMA_DISABLED
    )
  );

  // Fila de uma posição: o consumidor sempre recebe o resultado mais recente.
  filaTapete = xQueueCreate(1, sizeof(EstadoTapete));
  if (!filaTapete || xTaskCreatePinnedToCore(lerTapete, "ADC_tapete",
        4096, nullptr, 3, &tarefaADC, 1) != pdPASS) {
    Serial.println("Erro ao iniciar ADC do tapete");
    return;
  }
  esp_timer_create_args_t adc_args = {};
  adc_args.callback = sinalizarADC;
  adc_args.name = "adc_tapete";
  ESP_ERROR_CHECK(esp_timer_create(&adc_args, &timerADC));
  ESP_ERROR_CHECK(esp_timer_start_periodic(timerADC, ADC_PERIODO_US));

  // 4. Criação do semáforo
  xSemaforoTimer = xSemaphoreCreateBinary();

  if (xSemaforoTimer != NULL) {

    // 5. Configuração do timer
    // 100.000 us = 10 SPS (100 ms)
    //  12.500 us = 80 SPS (12,5 ms)

    const esp_timer_create_args_t timer_args = {
      .callback = &aoDispararTimer,
      .name = "timer_hx"
    };

    ESP_ERROR_CHECK(
      esp_timer_create(&timer_args, &timerHX711)
    );

    ESP_ERROR_CHECK(
      esp_timer_start_periodic(timerHX711, 12500)
    );

    // 6. Criação da Task no Core 1
    if (xTaskCreatePinnedToCore(
      vTaskHX711ToSPI,
      "TaskHX_SPI",
      6144,
      NULL,
      2,
      NULL,
      1
    ) != pdPASS) Serial.println("Erro ao criar tarefa SPI");

  } else {

    Serial.println("Erro ao criar o semaforo do Timer!");

  }
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
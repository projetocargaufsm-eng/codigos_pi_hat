#include <Arduino.h>
#include "driver/spi_slave.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "HX711.h"

// ESP32 clássico, Arduino-ESP32. READY (GPIO25) -> BCM22 do Pi.
constexpr gpio_num_t READY_PIN=GPIO_NUM_25;
constexpr int ADC_PIN=33, HX_DATA=27, HX_CLK=26;
constexpr uint32_t PERIOD=200, WINDOW=12500;
constexpr unsigned CAP=72;
static_assert(PERIOD*CAP>=WINDOW,"Aumente o periodo ou mude o protocolo");
struct Point { uint16_t offset,mv; };
struct Frame {
  uint32_t magic,seq,tx,hxTime;
  int32_t raw;
  uint32_t base;
  uint16_t count;
  uint8_t valid,flags;
  Point points[CAP];
  uint32_t crc;
};
static_assert(sizeof(Frame)==320,"Formato incorreto");
DMA_ATTR static Frame wireFrame;
HX711 scale;
QueueHandle_t batches, prepared, logs;
TaskHandle_t reader;
esp_timer_handle_t ticker;
static void tickADC(void*) { xTaskNotifyGive(reader); }
static void IRAM_ATTR armed(spi_slave_transaction_t*) { gpio_set_level(READY_PIN,1); }
static void IRAM_ATTR finished(spi_slave_transaction_t*) { gpio_set_level(READY_PIN,0); }

static uint32_t checksum(const uint8_t* p,size_t len){
  uint32_t v=0xffffffffu;
  while(len--){
    v^=*p++;
    for(int j=0;j<8;++j)v=(v>>1)^((v&1)?0xedb88320u:0u);
  }
  return ~v;
}

static void acquire(void*){
  Frame f={};
  uint32_t seq=0;
  int64_t start=0,previous=0;
  for(;;){
    uint32_t ticks=ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
    int64_t a=esp_timer_get_time();
    uint32_t mv=analogReadMilliVolts(ADC_PIN);
    int64_t end=esp_timer_get_time();
    // Aproximação do instante da conversão pelo centro da chamada.
    int64_t t=a+(end-a)/2;
    if(!start)start=t;
    if(t-start>=WINDOW){
      f.seq=seq++;
      f.base=(uint32_t)start;
      if(t-start>=2*WINDOW)f.flags|=2;
      // A sequência avança mesmo quando uma fila lotada impede o envio.
      xQueueSend(batches,&f,0);
      xQueueSend(logs,&f,0); // logger detecta perdas pela sequência
      f=Frame{};
      start+=((t-start)/WINDOW)*WINDOW;
    }
    if(ticks>1)f.flags|=4;
    if((previous && t-previous>2000)||end-a>2000)f.flags|=2;
    previous=t;
    if(f.count<CAP)f.points[f.count++]={(uint16_t)(t-start),(uint16_t)mv};
    else f.flags|=1;
  }
}
static void readHX(void*){
  Frame f;
  for(;;){
    if(xQueueReceive(batches,&f,portMAX_DELAY)!=pdTRUE)continue;
    f.hxTime=(uint32_t)esp_timer_get_time();
    if(scale.is_ready()){
      f.raw=scale.read();
      f.valid=1;
    }
    xQueueSend(prepared,&f,0);
  }
}
static void transmitSPI(void*){
  for(;;){
    if(xQueueReceive(prepared,&wireFrame,portMAX_DELAY)!=pdTRUE)continue;
    // Ao reconectar, drene a fila antiga sem reproduzir ensaios atrasados.
    if((uint32_t)((uint32_t)esp_timer_get_time()-wireFrame.hxTime)>100000u)continue;
    wireFrame.magic=0x32434441; // ADC2
    wireFrame.tx=(uint32_t)esp_timer_get_time();
    wireFrame.crc=checksum((const uint8_t*)&wireFrame,sizeof(Frame)-4);
    spi_slave_transaction_t tr={};
    tr.tx_buffer=&wireFrame;
    tr.length=sizeof(Frame)*8;
    ESP_ERROR_CHECK(spi_slave_transmit(SPI3_HOST,&tr,portMAX_DELAY));
    // Pulso baixo separa quadros consecutivos quando há fila.
    delayMicroseconds(150);
  }
}
static void printADC(void*){
  Frame f;
  uint32_t expected=0;
  char text[CAP*20+1];
  for(;;){
    if(xQueueReceive(logs,&f,portMAX_DELAY)!=pdTRUE)continue;
    if(expected!=f.seq)Serial.printf("# lacuna serial %lu\n",(unsigned long)(f.seq-expected));
    expected=f.seq+1;
    size_t n=0;
    for(unsigned i=0;i<f.count;i++){
      const Point &p=f.points[i];
      n+=snprintf(text+n,sizeof(text)-n,"%lu,%u\n",(unsigned long)(uint32_t)(f.base+p.offset),(unsigned)p.mv);
    }
    Serial.write((const uint8_t*)text,n);
  }
}
void setup(){
  Serial.begin(921600);
  Serial.println("# timestamp_us,mV");
  analogReadResolution(12);
  analogSetPinAttenuation(ADC_PIN,ADC_11db);
  scale.begin(HX_DATA,HX_CLK);
  gpio_set_direction(READY_PIN,GPIO_MODE_OUTPUT);
  gpio_set_level(READY_PIN,0);
  spi_bus_config_t bus={};
  bus.mosi_io_num=23; bus.miso_io_num=19; bus.sclk_io_num=18;
  bus.quadwp_io_num=-1;bus.quadhd_io_num=-1;bus.max_transfer_sz=sizeof(Frame);
  spi_slave_interface_config_t cfg={};
  cfg.spics_io_num=4;cfg.mode=1;cfg.queue_size=1;
  cfg.post_setup_cb=armed;cfg.post_trans_cb=finished;
  ESP_ERROR_CHECK(spi_slave_initialize(SPI3_HOST,&bus,&cfg,SPI_DMA_CH_AUTO));
  batches=xQueueCreate(8,sizeof(Frame));prepared=xQueueCreate(32,sizeof(Frame));logs=xQueueCreate(16,sizeof(Frame));
  if(!batches||!prepared||!logs||
     xTaskCreatePinnedToCore(acquire,"ADC",4096,nullptr,5,&reader,1)!=pdPASS||
     xTaskCreatePinnedToCore(readHX,"HX",4096,nullptr,4,nullptr,0)!=pdPASS||
     xTaskCreatePinnedToCore(transmitSPI,"SPI",4096,nullptr,3,nullptr,0)!=pdPASS||
     xTaskCreatePinnedToCore(printADC,"CSV",6144,nullptr,1,nullptr,0)!=pdPASS){
    Serial.println("# Falha ao criar tarefas ou filas");return;
  }
  esp_timer_create_args_t args={};
  args.callback=tickADC;args.name="ADC";
  ESP_ERROR_CHECK(esp_timer_create(&args,&ticker));
  ESP_ERROR_CHECK(esp_timer_start_periodic(ticker,PERIOD));
}
void loop(){delay(1000);}

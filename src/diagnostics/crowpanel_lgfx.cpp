#include <Arduino.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
class CrowDisplay : public lgfx::LGFX_Device {
 lgfx::Panel_ILI9488 panel;
 lgfx::Bus_SPI bus;
public:
 CrowDisplay(){
  auto b=bus.config();
  b.spi_host=SPI3_HOST; b.spi_mode=0; b.freq_write=40000000;
  b.freq_read=16000000; b.spi_3wire=false; b.use_lock=true;
  b.dma_channel=SPI_DMA_CH_AUTO; b.pin_sclk=42; b.pin_mosi=39;
  b.pin_miso=-1; b.pin_dc=41; bus.config(b); panel.setBus(&bus);
  auto p=panel.config();
  p.pin_cs=40; p.pin_rst=-1; p.pin_busy=-1;
  p.memory_width=320; p.memory_height=480; p.panel_width=320; p.panel_height=480;
  p.offset_x=0; p.offset_y=0; p.offset_rotation=0;
  p.readable=false; p.invert=true; p.rgb_order=false;
  panel.config(p); setPanel(&panel);
 }
};
static CrowDisplay lcd;
void setup(){
 Serial.begin(115200);
 pinMode(38,OUTPUT); digitalWrite(38,LOW);
 lcd.init(); lcd.setRotation(1); lcd.fillScreen(0);
 digitalWrite(38,HIGH);
}
void loop(){
 static unsigned n=0;
 const uint16_t colors[]={0xf800,0x07e0,0x001f,0x0000};
 uint32_t t=micros();
 lcd.fillScreen(colors[n++%4]); lcd.waitDMA();
 uint32_t elapsed=micros()-t;
 lcd.setTextColor(0xffff); lcd.setTextSize(2); lcd.setCursor(12,12);
 lcd.printf("LovyanGFX 40 MHz\nFill: %lu us",(unsigned long)elapsed);
 Serial.printf("fill=%lu us\n",(unsigned long)elapsed);
 delay(1500);
}

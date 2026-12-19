#pragma once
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

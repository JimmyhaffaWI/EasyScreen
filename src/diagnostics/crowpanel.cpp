#include <Arduino.h>
#include <TFT_eSPI.h>
#include <Wire.h>
#include <esp_heap_caps.h>
void setup() {
  Serial.begin(115200);
  delay(3000);
  Serial.printf("[diag] flash=%u psram=%u free=%u\n", (unsigned)ESP.getFlashChipSize(), (unsigned)ESP.getPsramSize(), (unsigned)ESP.getFreeHeap());
  Serial.println("[diag] allocating frame buffer");
  void* frame = heap_caps_malloc(480*320*2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  Serial.printf("[diag] frame allocation: %s\n", frame ? "OK" : "FAILED");
  if(frame) { memset(frame, 0x55, 480*320*2); free(frame); }
  Serial.println("[diag] constructing TFT"); Serial.flush();
  static TFT_eSPI display;
  Serial.println("[diag] TFT init"); Serial.flush();
  display.init();
  display.setRotation(1);
  pinMode(38, OUTPUT); digitalWrite(38, HIGH);
  const uint16_t colors[] = {TFT_RED,TFT_GREEN,TFT_BLUE,TFT_WHITE,TFT_BLACK};
  for(auto color: colors) { Serial.printf("[diag] fill %04x\n", color); Serial.flush(); display.fillScreen(color); delay(1000); }
  Serial.println("[diag] display OK; initializing touch bus");
  pinMode(47, OUTPUT); pinMode(48, OUTPUT);
  digitalWrite(48, LOW); digitalWrite(47, HIGH); delay(15);
  digitalWrite(48, HIGH); delay(10); digitalWrite(47, LOW); delay(50); pinMode(47, INPUT);
  Wire.begin(15,16,100000);
  for(uint8_t addr: {0x14,0x5d}) { Wire.beginTransmission(addr); Serial.printf("[diag] touch address %02x result %u\n", addr, Wire.endTransmission()); }
  Serial.println("[diag] hardware checks complete");
  display.setTextColor(TFT_WHITE,TFT_BLACK); display.drawString("Hardware checks complete", 10, 10, 2);
}
void loop() { Serial.println("[diag] alive"); delay(2000); }

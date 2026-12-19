#include <Arduino.h>
#include <TFT_eSPI.h>
#include <Wire.h>
static TFT_eSPI* d;
static uint8_t addr=0;
static int w=0,h=0;
static unsigned good=0,bad=0,frames=0;
static bool down=false;
static int x=0,y=0,px=-1,py=-1;
static uint8_t bytes[8]={};
static bool rd(uint16_t reg,uint8_t* p,int n){
  Wire.beginTransmission(addr); Wire.write(uint8_t(reg>>8)); Wire.write(uint8_t(reg));
  if(Wire.endTransmission(false)!=0 || Wire.requestFrom((int)addr,n)!=n){++bad;return false;}
  for(int i=0;i<n;i++)p[i]=Wire.read(); ++good;return true;
}
static void ack(){Wire.beginTransmission(addr);Wire.write(0x81);Wire.write(0x4e);Wire.write(0);if(Wire.endTransmission())++bad;}
static void line(int yy,const char* s){d->fillRect(0,yy,480,20,TFT_BLACK);d->drawString(s,8,yy,2);}
void setup(){
 Serial.begin(115200);delay(1000);
 static TFT_eSPI panel;d=&panel;d->init();d->setRotation(1);
 pinMode(38,OUTPUT);digitalWrite(38,HIGH);d->fillScreen(TFT_BLACK);d->setTextColor(TFT_WHITE,TFT_BLACK);
 line(0,"CrowPanel GT911 standalone touch test");
 pinMode(47,OUTPUT);pinMode(48,OUTPUT);digitalWrite(48,LOW);digitalWrite(47,HIGH);delay(15);
 digitalWrite(48,HIGH);delay(10);digitalWrite(47,LOW);delay(50);pinMode(47,INPUT);
 Wire.begin(15,16,100000);
 for(uint8_t a: {0x14,0x5d}){Wire.beginTransmission(a);if(Wire.endTransmission()==0){addr=a;break;}}
 char b[100];uint8_t id[5]={},cfg[4]={};
 if(addr){rd(0x8140,id,4);if(rd(0x8048,cfg,4)){w=cfg[0]|cfg[1]<<8;h=cfg[2]|cfg[3]<<8;}}
 snprintf(b,sizeof(b),"I2C: %02X  ID: %s  Resolution: %d x %d",addr,id,w,h);line(22,b);
 line(44,"Touch corners and center; raw bytes shown below.");
}
void loop(){
 if(addr){
 uint8_t st=0;
 if(rd(0x814e,&st,1)&&(st&0x80)){
 ++frames;int n=st&15;
 if(n==0)down=false;
 else if(n<=5&&rd(0x814f,bytes,8)){
 down=true;x=bytes[1]|bytes[2]<<8;y=bytes[3]|bytes[4]<<8;
 if(w>0&&h>0&&x<w&&y<h){
 int nx=w>=h?x*480/w:y*480/h;
 int ny=w>=h?y*320/h:(w-1-x)*320/w;
 if(px>=0&&py>=150)d->fillCircle(px,py,5,TFT_BLACK);
 px=nx;py=ny;if(py>=150)d->fillCircle(px,py,5,TFT_GREEN);
 }
 }
 ack();
 }
 }
 static unsigned last=0;
 if(millis()-last>=200){last=millis();char b[100];
 snprintf(b,sizeof(b),"%s  Raw: %d,%d  Mapped: %d,%d",down?"DOWN":"UP",x,y,px,py);line(66,b);
 snprintf(b,sizeof(b),"Bytes: %02X %02X %02X %02X %02X %02X %02X %02X",bytes[0],bytes[1],bytes[2],bytes[3],bytes[4],bytes[5],bytes[6],bytes[7]);line(88,b);
 snprintf(b,sizeof(b),"Frames: %u  Reads OK: %u  Errors: %u",frames,good,bad);line(110,b);
 }
 delay(15);
}

#pragma once
#include <Adafruit_GFX.h>
struct Adafruit_SSD1351{uint16_t px[128*128]={};bool on=true;uint8_t master=15;int pushes=0;Adafruit_SSD1351(int,int,SPIClass*,int,int,int){} void begin(long){on=true;} void setRotation(int){} void enableDisplay(bool b){on=b;}
 void drawRGBBitmap(int x,int y,uint16_t*b,int w,int h){pushes++;for(int j=0;j<h;j++)for(int i=0;i<w;i++)px[(y+j)*128+x+i]=b[j*w+i];sim::advance(w*h*2);} void sendCommand(uint8_t c,const uint8_t*d=0,int n=0){if(c==0xAE)on=false;if(c==0xAF)on=true;if(c==0xC7)master=d[0];} };

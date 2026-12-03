#pragma once
#include "Arduino.h"
struct SPISettings { SPISettings(uint32_t=0,int=0,int=0){} };
struct SPIClass { void begin(int,int,int,int){} void beginTransaction(SPISettings){} void endTransaction(){} uint8_t transfer(uint8_t){return 0;} void writeBytes(const uint8_t*,uint32_t){} };
static SPIClass SPI;

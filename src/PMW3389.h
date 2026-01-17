#ifndef PMW3389_H
#define PMW3389_H

#include <Arduino.h>
#include <SPI.h>

// Sensor data structure
struct PMW3389_Data {
  int16_t dx;
  int16_t dy;
  byte squal;
  bool motion;
};

class PMW3389 {
public:
  PMW3389(int ncs, int sck, int miso, int mosi, int mot);

  void begin();
  void setCPI(int cpi);
  PMW3389_Data read();

  // Interrupt support
  void attachMotionInterrupt(void (*isr)());

private:
  int _ncs, _sck, _miso, _mosi, _mot;

  void comBegin();
  void comEnd();
  void writeReg(byte reg, byte data);
  byte readReg(byte reg);
  void uploadFirmware();
};

#endif

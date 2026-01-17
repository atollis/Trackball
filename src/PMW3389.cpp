#include "PMW3389.h"
#include "SROM_PMW3389.h"

// Register definitions
#define REG_PRODUCT_ID      0x00
#define REG_MOTION          0x02
#define REG_DELTA_X_L       0x03
#define REG_DELTA_X_H       0x04
#define REG_DELTA_Y_L       0x05
#define REG_DELTA_Y_H       0x06
#define REG_SQUAL           0x07
#define REG_CONFIG2         0x10
#define REG_RESOLUTION_L    0x0E
#define REG_RESOLUTION_H    0x0F
#define REG_SROM_ENABLE     0x13
#define REG_SROM_ID         0x2A
#define REG_POWER_UP_RESET  0x3A
#define REG_SHUTDOWN        0x3B
#define REG_MOTION_BURST    0x50
#define REG_SROM_LOAD_BURST 0x62

PMW3389::PMW3389(int ncs, int sck, int miso, int mosi, int mot)
  : _ncs(ncs), _sck(sck), _miso(miso), _mosi(mosi), _mot(mot) {}

void PMW3389::comBegin() {
  digitalWrite(_ncs, LOW);
}

void PMW3389::comEnd() {
  digitalWrite(_ncs, HIGH);
}

void PMW3389::writeReg(byte reg, byte data) {
  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE3));
  comBegin();
  SPI.transfer(reg | 0x80);
  SPI.transfer(data);
  delayMicroseconds(35);
  comEnd();
  SPI.endTransaction();
  delayMicroseconds(100);
}

byte PMW3389::readReg(byte reg) {
  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE3));
  comBegin();
  SPI.transfer(reg & 0x7F);
  delayMicroseconds(160);
  byte data = SPI.transfer(0);
  comEnd();
  SPI.endTransaction();
  delayMicroseconds(20);
  return data;
}

void PMW3389::uploadFirmware() {
  writeReg(REG_CONFIG2, 0x00);
  writeReg(REG_SROM_ENABLE, 0x1D);
  delay(10);
  writeReg(REG_SROM_ENABLE, 0x18);

  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE3));
  comBegin();
  SPI.transfer(REG_SROM_LOAD_BURST | 0x80);
  delayMicroseconds(15);
  for (unsigned int i = 0; i < firmware_length; i++) {
    SPI.transfer(pgm_read_byte(firmware_data + i));
    delayMicroseconds(15);
  }
  comEnd();
  SPI.endTransaction();
  delay(10);
}

void PMW3389::begin() {
  pinMode(_ncs, OUTPUT);
  pinMode(_mot, INPUT_PULLUP);
  digitalWrite(_ncs, HIGH);

  SPI.begin(_sck, _miso, _mosi, -1);  // -1 for SS, we control NCS manually

  // Reset sequence
  comEnd();
  comBegin();
  comEnd();

  writeReg(REG_SHUTDOWN, 0xB6);
  delay(300);

  comBegin();
  delayMicroseconds(40);
  comEnd();
  delayMicroseconds(40);

  writeReg(REG_POWER_UP_RESET, 0x5A);
  delay(50);

  // Clear motion registers
  readReg(REG_MOTION);
  readReg(REG_DELTA_X_L);
  readReg(REG_DELTA_X_H);
  readReg(REG_DELTA_Y_L);
  readReg(REG_DELTA_Y_H);

  uploadFirmware();
  setCPI(800);

  // Verify communication
  byte pid = readReg(REG_PRODUCT_ID);
  Serial.print("PMW3389 Product ID: 0x");
  Serial.println(pid, HEX);
  if (pid != 0x47) {
    Serial.println("WARNING: Expected 0x47 - check SPI wiring");
  }
}

void PMW3389::setCPI(int cpi) {
  int v = constrain(cpi, 50, 16000) / 50;
  writeReg(REG_RESOLUTION_L, v & 0xFF);
  writeReg(REG_RESOLUTION_H, (v >> 8) & 0xFF);
}

void PMW3389::attachMotionInterrupt(void (*isr)()) {
  attachInterrupt(digitalPinToInterrupt(_mot), isr, FALLING);
}

PMW3389_Data PMW3389::read() {
  PMW3389_Data data = {0, 0, 0, false};
  byte burstBuffer[12];

  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE3));
  comBegin();
  SPI.transfer(REG_MOTION_BURST);
  delayMicroseconds(35);
  for (int i = 0; i < 12; i++) {
    burstBuffer[i] = SPI.transfer(0);
  }
  comEnd();
  SPI.endTransaction();

  data.motion = (burstBuffer[0] & 0x80);
  data.dx = (int16_t)(burstBuffer[3] << 8 | burstBuffer[2]);
  data.dy = (int16_t)(burstBuffer[5] << 8 | burstBuffer[4]);
  data.squal = burstBuffer[6];

  return data;
}

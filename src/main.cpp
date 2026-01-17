#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_NeoPixel.h>
#include <Adafruit_MCP23X17.h>
#include <BleCompositeHID.h>
#include <MouseDevice.h>
#include "SROM_PMW3389.h"

// OLED & NeoPixel Setup
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 32
#define OLED_RESET -1
#define SCREEN_ADDRESS 0x3C
#define I2C_SDA 1
#define I2C_SCL 2
#define NEOPIXEL_PIN 48

// MCP23X17 I/O Expander (Wire1 - pins 8,9)
#define MCP_SDA 8
#define MCP_SCL 9
#define MCP_ADDRESS 0x20

// MCP23X17 Pin Assignments
#define BTN_LEFT    0   // GPA0
#define BTN_RIGHT   1   // GPA1
#define BTN_MIDDLE  2   // GPA2
#define BTN_BACK    3   // GPA3
#define BTN_FORWARD 4   // GPA4
#define LED_STATUS  8   // GPB0

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);
Adafruit_NeoPixel pixel(1, NEOPIXEL_PIN, NEO_GRB + NEO_KHZ800);
Adafruit_MCP23X17 mcp;

// BLE Mouse
MouseDevice mouse;
BleCompositeHID compositeHID("Trackball", "DIY", 100);

// Mouse delta accumulators
int16_t mouseDx = 0;
int16_t mouseDy = 0;

// Button state
uint8_t buttonState = 0;

// Sensor Pins
const int PIN_SENSOR_SCK  = 11;
const int PIN_SENSOR_MISO = 13;
const int PIN_SENSOR_MOSI = 12;
const int PIN_SENSOR_NCS  = 14;
const int PIN_SENSOR_MOT  = 10;

// Registers
#define Motion_Burst    0x50
#define SROM_Load_Burst 0x62
#define Config2         0x10
#define Resolution_L    0x0E
#define Resolution_H    0x0F
#define SROM_Enable     0x13
#define Power_Up_Reset  0x3A
#define Shutdown        0x3B

// Global Variables
volatile bool motionDetected = false;
float cursorX = 64.0;
float cursorY = 16.0;
byte lastSqual = 0;

void IRAM_ATTR motionISR() {
  motionDetected = true;
}

// --- SPI Communication Helpers ---
void adns_com_begin() { digitalWrite(PIN_SENSOR_NCS, LOW); }
void adns_com_end()   { digitalWrite(PIN_SENSOR_NCS, HIGH); }

void adns_write_reg(byte reg_addr, byte data) {
  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE3));
  adns_com_begin();
  SPI.transfer(reg_addr | 0x80);
  SPI.transfer(data);
  delayMicroseconds(35);
  adns_com_end();
  SPI.endTransaction();
  delayMicroseconds(100);
}

void adns_upload_firmware() {
  adns_write_reg(Config2, 0x00);
  adns_write_reg(SROM_Enable, 0x1D);
  delay(10);
  adns_write_reg(SROM_Enable, 0x18);
  
  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE3));
  adns_com_begin();
  SPI.transfer(SROM_Load_Burst | 0x80);
  delayMicroseconds(15);
  for (unsigned int i = 0; i < firmware_length; i++) {
    SPI.transfer(pgm_read_byte(firmware_data + i));
    delayMicroseconds(15);
  }
  adns_com_end();
  SPI.endTransaction();
  delay(10);
}

void setCPI(int cpi) {
  int v = constrain(cpi, 50, 16000) / 50;
  adns_write_reg(Resolution_L, v & 0xFF);
  adns_write_reg(Resolution_H, (v >> 8) & 0xFF);
}

void initSensor() {
  adns_com_end();
  adns_com_begin();
  adns_com_end();
  adns_write_reg(Shutdown, 0xB6);
  delay(300);
  adns_write_reg(Power_Up_Reset, 0x5A);
  delay(50);
  adns_upload_firmware();
  setCPI(1600);  // Higher CPI for better tracking, sensitivity adjusted to compensate
}

void readBurst() {
  byte burstBuffer[12];
  
  // 1. Lock SPI bus for the sensor
  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE3));
  adns_com_begin();
  
  SPI.transfer(Motion_Burst); 
  delayMicroseconds(35);
  for (int i = 0; i < 12; i++) {
    burstBuffer[i] = SPI.transfer(0);
  }
  
  adns_com_end();
  SPI.endTransaction(); // 2. Release bus so OLED can use it

  // 3. Parse raw sensor data
  int16_t sensorX = (int16_t)(burstBuffer[3] << 8 | burstBuffer[2]);
  int16_t sensorY = (int16_t)(burstBuffer[5] << 8 | burstBuffer[4]);
  lastSqual = burstBuffer[6];

  if (burstBuffer[0] & 0x80) {
    // 4. Map sensor axes to output axes (swap & invert for sensor orientation)
    int16_t mappedDx = -sensorY;
    int16_t mappedDy = -sensorX;

    // 5. Accumulate for BLE mouse
    mouseDx += mappedDx;
    mouseDy += mappedDy;

    // 6. Update screen cursor position (scaled for tiny display)
    cursorX += (mappedDx * 0.025f);
    cursorY += (mappedDy * 0.025f);

    // 6. Wrapping Logic
    if (cursorX < 0) cursorX = SCREEN_WIDTH;
    if (cursorX > SCREEN_WIDTH) cursorX = 0;
    if (cursorY < 0) cursorY = SCREEN_HEIGHT;
    if (cursorY > SCREEN_HEIGHT) cursorY = 0;
  }
}

void setup() {
  Serial.begin(115200);
  
  // Initialize I2C Display
  Wire.begin(I2C_SDA, I2C_SCL);
  if(!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println("Display Failed");
  }
  display.clearDisplay();
  display.display();

  pixel.begin();
  pixel.setBrightness(30);
  pixel.show();

  // Initialize SPI Sensor
  pinMode(PIN_SENSOR_NCS, OUTPUT);
  digitalWrite(PIN_SENSOR_NCS, HIGH);
  pinMode(PIN_SENSOR_MOT, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_SENSOR_MOT), motionISR, FALLING);

  SPI.begin(PIN_SENSOR_SCK, PIN_SENSOR_MISO, PIN_SENSOR_MOSI, PIN_SENSOR_NCS);

  initSensor();

  // Initialize MCP23X17 on Wire1 (AFTER sensor init)
  Wire1.begin(MCP_SDA, MCP_SCL);
  if (!mcp.begin_I2C(MCP_ADDRESS, &Wire1)) {
    Serial.println("MCP23X17 failed");
  } else {
    mcp.pinMode(BTN_LEFT, INPUT_PULLUP);
    mcp.pinMode(BTN_RIGHT, INPUT_PULLUP);
    mcp.pinMode(BTN_MIDDLE, INPUT_PULLUP);
    mcp.pinMode(BTN_BACK, INPUT_PULLUP);
    mcp.pinMode(BTN_FORWARD, INPUT_PULLUP);
    mcp.pinMode(LED_STATUS, OUTPUT);
    mcp.digitalWrite(LED_STATUS, LOW);
    Serial.println("MCP23X17 ready");
  }

  // Initialize BLE Mouse
  compositeHID.addDevice(&mouse);
  compositeHID.begin();
  Serial.println("BLE started - pair with 'Trackball'");

  Serial.println("System Ready");
}

void loop() {
  if (motionDetected) {
    motionDetected = false;
    readBurst(); 
  }

  // Read MCP23X17 buttons
  static unsigned long lastButtonRead = 0;
  if (millis() - lastButtonRead > 10) {
    buttonState = 0;
    if (!mcp.digitalRead(BTN_LEFT))    buttonState |= (1 << 0);
    if (!mcp.digitalRead(BTN_RIGHT))   buttonState |= (1 << 1);
    if (!mcp.digitalRead(BTN_MIDDLE))  buttonState |= (1 << 2);
    if (!mcp.digitalRead(BTN_BACK))    buttonState |= (1 << 3);
    if (!mcp.digitalRead(BTN_FORWARD)) buttonState |= (1 << 4);

    // Status LED on when left button pressed
    mcp.digitalWrite(LED_STATUS, (buttonState & 0x01) ? HIGH : LOW);

    lastButtonRead = millis();
  }

  // Send BLE mouse movement
  if (compositeHID.isConnected() && (mouseDx != 0 || mouseDy != 0)) {
    mouse.mouseMove(mouseDx, mouseDy);
    mouseDx = 0;
    mouseDy = 0;
  }

  static unsigned long lastUpdate = 0;
  if (millis() - lastUpdate > 30) { // ~33fps
    display.clearDisplay();

    // Dotted border (appears dimmer)
    for (int x = 0; x < SCREEN_WIDTH; x += 2) {
      display.drawPixel(x, 0, SSD1306_WHITE);
      display.drawPixel(x, SCREEN_HEIGHT - 1, SSD1306_WHITE);
    }
    for (int y = 0; y < SCREEN_HEIGHT; y += 2) {
      display.drawPixel(0, y, SSD1306_WHITE);
      display.drawPixel(SCREEN_WIDTH - 1, y, SSD1306_WHITE);
    }
    
    // Set text properties
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    
    // Position the SQUAL value where the cursor is
    // Subtract 4 or 5 from X/Y to keep the text centered on the point
    display.setCursor((int)cursorX - 4, (int)cursorY - 4);
    display.print(lastSqual);
    
    // Optional: Draw a tiny 1-pixel dot in the center of the number
    // so you can still see the exact "point" of precision
    display.drawPixel((int)cursorX, (int)cursorY, SSD1306_WHITE);

    // Show button state
    display.setCursor(0, 0);
    display.print("B:");
    display.print(buttonState, BIN);

    display.display();
    lastUpdate = millis();
  }
}
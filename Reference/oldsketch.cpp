

//Based on //https://github.com/BenMakesEverything/PMW3389_Mouse

#include <SPI.h>
#include <pgmspace.h>
#include <BleCombo.h>  // https://github.com/peter-pakanun/ESP32-BLE-Combo
#include <Adafruit_NeoPixel.h>
#include <Adafruit_MCP23X17.h>

BleCombo bleCombo;

/* Port Expander */

Adafruit_MCP23X17 mcp;

/* ============================================================================
   NEOPIXEL SETUP
============================================================================ */
#define PIN_NEOPIXEL 22
#define NUM_PIXELS 5

Adafruit_NeoPixel pixels(NUM_PIXELS, PIN_NEOPIXEL, NEO_GRB + NEO_KHZ800);
// NeoPixel animation variables
unsigned long lastActivityTime = 0;        // Tracks the last time the ball moved
const unsigned long SLEEP_TIMEOUT = 5000;  // 30 seconds in milliseconds
const unsigned long FADE_DURATION = 1000;  // 3 seconds fade-out
uint8_t maxBrightness = 250;
uint8_t minBrightness = 10;
uint8_t currentBrightness = maxBrightness;
const float BRIGHTNESS_GAMMA = 2.2f;  // perceptual correction


/* ============================================================================
   PINS
============================================================================ */
const int ncs = 5;

// Mouse buttons (active LOW)
#define PIN_BTN_THUMB_MAIN 33
#define PIN_BTN_THUMB_MIDDLE_TOP 32
#define PIN_BTN_THUMB_MIDDLE_BOTTOM 15
#define PIN_BTN_THUMB_LEFT_TOP 17
#define PIN_BTN_THUMB_LEFT_BOTTOM 16
#define PIN_BTN_THUMB_RIGHT_TOP 21
#define PIN_BTN_THUMB_RIGHT_BOTTOM 3

#define PIN_BTN_DPAD_UP 13
#define PIN_BTN_DPAD_DOWN 27
#define PIN_BTN_DPAD_LEFT 12
#define PIN_BTN_DPAD_RIGHT 14

#define PIN_BTN_RIGHT 25
#define PIN_BTN_RIGHT_SECONDARY 26

#define PIN_BTN_RIGHT_TOP 4
// #define PIN_BTN_RIGHT_BOTTOM 


/* ============================================================================
   GLOBALS
============================================================================ */
const int CPI = 700;

float x = 0;
float y = 0;

bool inBurst = false;
unsigned long lastTS = 0;

bool DEBUG_MODE = true;
unsigned long lastDebugPrint = 0;
unsigned long debugPrintInterval = 500000;

extern const unsigned short firmware_length;
extern const unsigned char firmware_data[];

long movementAccumulator = 0;  // Stores movement to scroll the rainbow


/* ============================================================================
   MODES
============================================================================ */
enum Mode {
  MODE_MOUSE,
  MODE_SCROLL,
  MODE_VOLUME
};

Mode currentMode = MODE_MOUSE;

bool MODEA_pressed = false;  // Scroll mode
bool MODEB_pressed = false;  // Volume mode


/* ============================================================================
   SMOOTH SCROLL / VOLUME ACCUMULATORS
============================================================================ */
int scrollAccum = 0;
int volumeAccum = 0;

const int SCROLL_THRESHOLD = 25;
const int VOLUME_THRESHOLD = 40;

/* ============================================================================
   MOUSE ACCELERATION SETTINGS
============================================================================ */
const float ACCEL_THRESHOLD_LOW = 5.0;
const float ACCEL_THRESHOLD_HIGH = 25.0;
const float ACCEL_MULTIPLIER_LOW = 1;
const float ACCEL_MULTIPLIER_MID = 1.0;
const float ACCEL_MULTIPLIER_HIGH = 1.4;
const float ACCEL_SMOOTHING = 0.2;
const float ACCEL_Y_HIGH = 1.4; 
const float ACCEL_X_HIGH = 1.77;
/* ============================================================================
   DEBOUNCING
============================================================================ */
const unsigned long DEBOUNCE_DELAY = 5;

struct ButtonState {
  bool currentState;
  bool lastState;
  unsigned long lastDebounceTime;
};

ButtonState btnLeft = { false, false, 0 };
ButtonState btnMiddleTop = { false, false, 0 };
ButtonState btnMiddleBottom = { false, false, 0 };
ButtonState btnLeftTop = { false, false, 0 };
ButtonState btnLeftBottom = { false, false, 0 };
ButtonState btnRightTop = { false, false, 0 };
ButtonState btnRightBottom = { false, false, 0 };

ButtonState btnDpadUp = { false, false, 0 };
ButtonState btnDpadDown = { false, false, 0 };
ButtonState btnDpadLeft = { false, false, 0 };
ButtonState btnDpadRight = { false, false, 0 };

ButtonState btnRight = { false, false, 0 };
ButtonState btnRightSecondary = { false, false, 0 };
ButtonState btnRightRightTop = { false, false, 0 };
ButtonState btnRightRightBottom = { false, false, 0 };

/* ============================================================================
   BUTTON HANDLING
============================================================================ */

bool debounceButton(int pin, ButtonState &btn) {
  bool reading = (digitalRead(pin) == LOW);
  if (reading != btn.lastState)
    btn.lastDebounceTime = millis();

  if ((millis() - btn.lastDebounceTime) > DEBOUNCE_DELAY) {
    if (reading != btn.currentState) {
      btn.currentState = reading;
      btn.lastState = reading;
      return true;
    }
  }

  btn.lastState = reading;
  return false;
}
/* MODE HANDLING*/
void updateMode() {
  // Read the current physical state of mode buttons
  bool volumeButtonPressed = (digitalRead(PIN_BTN_THUMB_LEFT_TOP) == LOW);
  bool scrollButtonPressed = (digitalRead(PIN_BTN_THUMB_LEFT_BOTTOM) == LOW);

  Mode previousMode = currentMode;

  // Priority: Volume > Scroll > Mouse (if neither pressed)
  if (volumeButtonPressed) {
    currentMode = MODE_VOLUME;
  } else if (scrollButtonPressed) {
    currentMode = MODE_SCROLL;
  } else {
    currentMode = MODE_MOUSE;
  }

  if (DEBUG_MODE && currentMode != previousMode) {
    Serial.print("Mode changed to: ");
    switch (currentMode) {
      case MODE_MOUSE:
        Serial.println("MOUSE");
        break;
      case MODE_SCROLL:
        Serial.println("SCROLL");
        break;
      case MODE_VOLUME:
        Serial.println("VOLUME");
        break;
    }
  }
}

void handleMouseButtons() {
  if (!bleCombo.isConnected()) return;

  if (debounceButton(PIN_BTN_THUMB_MAIN, btnLeft)) {
    if (btnLeft.currentState) bleCombo.press(MOUSE_LEFT);
    else bleCombo.release(MOUSE_LEFT);
  }

  if (debounceButton(PIN_BTN_THUMB_MIDDLE_TOP, btnMiddleTop)) {
    if (btnMiddleTop.currentState) bleCombo.press(MOUSE_MIDDLE);
    else bleCombo.release(MOUSE_MIDDLE);
  }

  if (debounceButton(PIN_BTN_THUMB_MIDDLE_BOTTOM, btnMiddleBottom)) {
    if (btnMiddleBottom.currentState) bleCombo.press((uint8_t)' ');
    else bleCombo.release((uint8_t)' ');
  }

  if (debounceButton(PIN_BTN_THUMB_RIGHT_TOP, btnRightTop)) {
    if (btnRightTop.currentState) bleCombo.press(MOUSE_FORWARD);
    else bleCombo.release(MOUSE_FORWARD);
  }

  if (debounceButton(PIN_BTN_THUMB_RIGHT_BOTTOM, btnRightBottom)) {
    if (btnRightBottom.currentState) bleCombo.press(MOUSE_BACK);
    else bleCombo.release(MOUSE_BACK);
  }

  // DPAD buttons
  if (debounceButton(PIN_BTN_DPAD_UP, btnDpadUp)) {
    if (btnDpadUp.currentState) bleCombo.press(KEY_UP_ARROW);
    else bleCombo.release(KEY_UP_ARROW);
  }

  if (debounceButton(PIN_BTN_DPAD_DOWN, btnDpadDown)) {
    if (btnDpadDown.currentState) bleCombo.press(KEY_DOWN_ARROW);  
    else bleCombo.release(KEY_DOWN_ARROW);
  }

  if (debounceButton(PIN_BTN_DPAD_LEFT, btnDpadLeft)) {
    if (btnDpadLeft.currentState) bleCombo.press(KEY_LEFT_ARROW);
    else bleCombo.release(KEY_LEFT_ARROW);
  }

  if (debounceButton(PIN_BTN_DPAD_RIGHT, btnDpadRight)) {
    if (btnDpadRight.currentState) bleCombo.press(KEY_RIGHT_ARROW);
    else bleCombo.release(KEY_RIGHT_ARROW);
  }

  if (debounceButton(PIN_BTN_RIGHT, btnRight)) {
    if (btnRight.currentState) bleCombo.press(MOUSE_RIGHT);
    else bleCombo.release(MOUSE_RIGHT);
  }

  if (debounceButton(PIN_BTN_RIGHT_SECONDARY, btnRightSecondary)) {
    if (btnRightSecondary.currentState) bleCombo.press(KEY_LEFT_CTRL);
    else bleCombo.release(KEY_LEFT_CTRL);
  }

  if (debounceButton(PIN_BTN_RIGHT_TOP, btnRightTop)) {
    if (btnRightTop.currentState) bleCombo.press(KEY_RIGHT_GUI);
    else bleCombo.release(KEY_RIGHT_GUI);
  }
}

/* ============================================================================
   SENSOR REGISTERS
============================================================================ */
#define Motion_Burst 0x50
#define SROM_Load_Burst 0x62
#define Config2 0x10
#define Resolution_L 0x0E
#define Resolution_H 0x0F
#define SROM_Enable 0x13
#define SROM_ID 0x2A
#define Power_Up_Reset 0x3A
#define Shutdown 0x3B
#define Product_ID 0x00
#define Inverse_Product_ID 0x3F

/* ============================================================================
   SENSOR COMMS
============================================================================ */
void adns_com_begin() {
  digitalWrite(ncs, LOW);
}
void adns_com_end() {
  digitalWrite(ncs, HIGH);
}

void adns_write_reg(byte reg_addr, byte data) {
  adns_com_begin();
  SPI.transfer(reg_addr | 0x80);
  SPI.transfer(data);
  delayMicroseconds(20);
  adns_com_end();
  delayMicroseconds(100);
}

byte adns_read_reg(byte reg_addr) {
  adns_com_begin();
  SPI.transfer(reg_addr & 0x7f);
  delayMicroseconds(35);
  byte data = SPI.transfer(0);
  adns_com_end();
  delayMicroseconds(19);
  return data;
}

/* ============================================================================
   ACCELERATION
============================================================================ */
float applyAcceleration(float delta, float highMultiplier) {
  float absDelta = abs(delta);
  float multiplier;

  if (absDelta < ACCEL_THRESHOLD_LOW) {
    multiplier = ACCEL_MULTIPLIER_LOW;
  } else if (absDelta < ACCEL_THRESHOLD_HIGH) {
    float t = (absDelta - ACCEL_THRESHOLD_LOW) / (ACCEL_THRESHOLD_HIGH - ACCEL_THRESHOLD_LOW);
    t = t * (1.0 - ACCEL_SMOOTHING) + (t * t * (3.0 - 2.0 * t)) * ACCEL_SMOOTHING;
    multiplier = ACCEL_MULTIPLIER_LOW + (ACCEL_MULTIPLIER_MID - ACCEL_MULTIPLIER_LOW) * t;
  } else {
    float t = min((absDelta - ACCEL_THRESHOLD_HIGH) / ACCEL_THRESHOLD_HIGH, 1.0f);
    t = t * (1.0 - ACCEL_SMOOTHING) + (t * t * (3.0 - 2.0 * t)) * ACCEL_SMOOTHING;
    // Use the specific high multiplier passed for this axis
    multiplier = ACCEL_MULTIPLIER_MID + (highMultiplier - ACCEL_MULTIPLIER_MID) * t;
  }

  return delta * multiplier;
}

/* ============================================================================
   TRACKBALL MOVEMENT HANDLING
============================================================================ */
void handleMouseMovement() {
  byte burstBuffer[12];

  adns_com_begin();
  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE3));
  SPI.transfer(Motion_Burst);
  delayMicroseconds(35);

  for (int i = 0; i < 12; i++)
    burstBuffer[i] = SPI.transfer(0);

  SPI.endTransaction();
  adns_com_end();

  bool motionDetected = (burstBuffer[0] & 0x80);

  if (bleCombo.isConnected()) {
  
    if (DEBUG_MODE) {
      unsigned long now = micros();
      if (now - lastDebugPrint > debugPrintInterval) {
        Serial.print("SQUAL: ");
        Serial.println(burstBuffer[6]);
        lastDebugPrint = now;
      }
    }

    y = (int16_t)(burstBuffer[3] << 8 | burstBuffer[2]);
    x = (int16_t)(burstBuffer[5] << 8 | burstBuffer[4]);

   //  const int DEAD_ZONE = 1;
   //  if (abs(x) < DEAD_ZONE) x = 0;
   //  if (abs(y) < DEAD_ZONE) y = 0;

     if (x == 0 && y == 0) return;

float accelX = applyAcceleration((float)x, ACCEL_Y_HIGH); 
    float accelY = applyAcceleration((float)y, ACCEL_X_HIGH);

    int16_t finalX = (int16_t)round(accelX);
    int16_t finalY = (int16_t)round(accelY);  

   //  if (finalX != 0 || finalY != 0) {
   //    lastActivityTime = millis();  // Reset the "Inactivity" timer
   //    movementAccumulator += (abs(finalX) + abs(finalY)) * 10;
   //  }

    /* ============================
         MODE BEHAVIOR
       ============================ */

    if (currentMode == MODE_SCROLL) {
      scrollAccum += finalX;

      if (scrollAccum >= SCROLL_THRESHOLD) {
        bleCombo.move(0, 0, +1);
        scrollAccum = 0;
      } else if (scrollAccum <= -SCROLL_THRESHOLD) {
        bleCombo.move(0, 0, -1);
        scrollAccum = 0;
      }
      return;
    }

    if (currentMode == MODE_VOLUME) {
      volumeAccum += finalX;

      if (volumeAccum >= VOLUME_THRESHOLD) {
        bleCombo.write(KEY_MEDIA_VOLUME_UP);
        volumeAccum = 0;
      } else if (volumeAccum <= -VOLUME_THRESHOLD) {
        bleCombo.write(KEY_MEDIA_VOLUME_DOWN);
        volumeAccum = 0;
      }
      return;
    }

    // Default mouse mode
    bleCombo.move(finalY, -finalX, 0);
  }

}
/* ============================================================================
   NEOPIXEL ANIMATIONS
============================================================================ */
void updateNeoPixels() {

  static float activePos = 2.0f;  // start centered
  static float activeColor = 0.0f;  // start centered
  const float moveSpeed = 0.01f;
  const float returnSpeed = 0.002f;

  // 1. Move based on vertical input
  activePos += y * moveSpeed;
  activeColor += x * moveSpeed;

  // 2. Return to center when idle
  if (y == 0) {
    activePos += (2.0f - activePos) * returnSpeed;
  }

  // 3. Soft clamp (prevents sticking)
  if (activePos < 0.1f) activePos = 0.1f;
  if (activePos > (NUM_PIXELS - 1) - 0.1f) activePos = (NUM_PIXELS - 1) - 0.1f;

  // 3. Soft clamp (prevents sticking)
  if (activeColor < 0.1f) activeColor = 0.1f;
  if (activeColor > 255 - 0.1f) activePos = 255 - 0.1f;

  // 4. Render LEDs
  for (int i = 0; i < NUM_PIXELS; i++) {

    float dist = fabs(activePos - i);

    float b = 1.0f - dist;
    if (b < 0.0f) b = 0.0f;

    uint8_t ledBrightness = (uint8_t)(b * currentBrightness);

    pixels.setPixelColor(i, pixels.Color(ledBrightness, ledBrightness, ledBrightness, ledBrightness));
  }

  pixels.show();
}


/* ============================================================================
   SENSOR STARTUP
============================================================================ */
void adns_upload_firmware() {
  adns_write_reg(Config2, 0x00);
  adns_write_reg(SROM_Enable, 0x1d);
  delay(10);
  adns_write_reg(SROM_Enable, 0x18);

  adns_com_begin();
  SPI.transfer(SROM_Load_Burst | 0x80);
  delayMicroseconds(15);

  for (int i = 0; i < firmware_length; i++) {
    SPI.transfer(pgm_read_byte(firmware_data + i));
    delayMicroseconds(15);
  }
  adns_com_end();
  delay(10);
}

void setCPI(int cpi) {
  unsigned v = cpi / 50;
  adns_write_reg(Resolution_L, v & 0xFF);
  adns_write_reg(Resolution_H, (v >> 8) & 0xFF);
}

void performStartup() {
  adns_com_end();
  adns_com_begin();
  adns_com_end();
  adns_write_reg(Shutdown, 0xb6);
  delay(300);
  adns_write_reg(Power_Up_Reset, 0x5a);
  delay(50);
  adns_upload_firmware();
  setCPI(CPI);
}

/* ============================================================================
   SETUP / LOOP
============================================================================ */
void setup() {
  Serial.begin(9600);
  delay(1500);

  pinMode(ncs, OUTPUT);
  // Initialize NeoPixels
  pixels.begin();
  pixels.setBrightness(50);  // Set brightness to 50/255 (adjust as needed)
  pixels.show();             // Initialize all pixels to 'off'

  // Mouse buttons
  pinMode(PIN_BTN_THUMB_MAIN, INPUT_PULLUP);
  pinMode(PIN_BTN_THUMB_MIDDLE_TOP, INPUT_PULLUP);
  pinMode(PIN_BTN_THUMB_MIDDLE_BOTTOM, INPUT_PULLUP);
  pinMode(PIN_BTN_THUMB_RIGHT_TOP, INPUT_PULLUP);
  pinMode(PIN_BTN_THUMB_RIGHT_BOTTOM, INPUT_PULLUP);
  pinMode(PIN_BTN_THUMB_LEFT_TOP, INPUT_PULLUP);
  pinMode(PIN_BTN_THUMB_LEFT_BOTTOM, INPUT_PULLUP);

  
  pinMode(PIN_BTN_RIGHT, INPUT_PULLUP);
  pinMode(PIN_BTN_RIGHT_SECONDARY, INPUT_PULLUP);
  pinMode(PIN_BTN_RIGHT_TOP, INPUT_PULLUP);

  // DPAD buttons
  pinMode(PIN_BTN_DPAD_UP, INPUT_PULLUP);
  pinMode(PIN_BTN_DPAD_DOWN, INPUT_PULLUP);
  pinMode(PIN_BTN_DPAD_LEFT, INPUT_PULLUP);
  pinMode(PIN_BTN_DPAD_RIGHT, INPUT_PULLUP);

  SPI.begin();
  SPI.setDataMode(SPI_MODE3);
  SPI.setBitOrder(MSBFIRST);

  performStartup();

  bleCombo.begin();
  Serial.println("BLE Combo started");

//   // Startup animation
//   for (int i = 0; i < NUM_PIXELS; i++) {
//     pixels.setPixelColor(i, pixels.Color(50, 0, 50));
//     pixels.show();
//     delay(100);
//   }
  pixels.clear();
  pixels.show();
}

void loop() {
  unsigned long now = micros();

  updateMode();

  if (bleCombo.isConnected()) {
    if (!inBurst) {
      adns_write_reg(Motion_Burst, 0x00);
      inBurst = true;
    }

    if (now - lastTS >= 2000) {
      handleMouseMovement();
      lastTS = now;
    }

    handleMouseButtons();

  } else {
    inBurst = false;
  }
  // Update NeoPixels
  updateNeoPixels();
}
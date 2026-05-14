#pragma once

#if defined(WT_WIO_TERMINAL)

#include <Arduino.h>
#include <math.h>
#include <TFT_eSPI.h>
#include "LIS3DHTR.h"

typedef struct {
  uint8_t Hours;
  uint8_t Minutes;
  uint8_t Seconds;
} RTC_TimeTypeDef;

typedef struct {
  uint8_t WeekDay;
  uint8_t Month;
  uint8_t Date;
  uint16_t Year;
} RTC_DateTypeDef;

class CompatButton {
 public:
  explicit CompatButton(uint8_t pin = 255) : pin_(pin) {}

  void begin() {
    if (pin_ != 255) pinMode(pin_, INPUT_PULLUP);
    current_ = false;
    prev_ = false;
    pressedEdge_ = false;
    releasedEdge_ = false;
    pressedAt_ = 0;
  }

  void update() {
    if (pin_ == 255) return;
    bool now = (digitalRead(pin_) == LOW);
    pressedEdge_ = (!prev_ && now);
    releasedEdge_ = (prev_ && !now);
    if (pressedEdge_) pressedAt_ = millis();
    prev_ = now;
    current_ = now;
  }

  bool isPressed() const { return current_; }
  bool wasPressed() {
    bool v = pressedEdge_;
    pressedEdge_ = false;
    return v;
  }
  bool wasReleased() {
    bool v = releasedEdge_;
    releasedEdge_ = false;
    return v;
  }
  bool pressedFor(uint32_t ms) const { return current_ && (millis() - pressedAt_ >= ms); }

 private:
  uint8_t pin_ = 255;
  bool current_ = false;
  bool prev_ = false;
  bool pressedEdge_ = false;
  bool releasedEdge_ = false;
  uint32_t pressedAt_ = 0;
};

class CompatImu {
 public:
  void Init() {
    Wire1.begin();
    lis_.begin(Wire1);
    lis_.setOutputDataRate(LIS3DHTR_DATARATE_25HZ);
    lis_.setFullScaleRange(LIS3DHTR_RANGE_2G);
    ready_ = true;
  }

  void getAccelData(float* ax, float* ay, float* az) {
    if (!ax || !ay || !az) return;
    if (!ready_) {
      *ax = 0;
      *ay = 0;
      *az = 1.0f;
      return;
    }
    *ax = lis_.getAccelerationX();
    *ay = lis_.getAccelerationY();
    *az = lis_.getAccelerationZ();
  }

 private:
  LIS3DHTR<TwoWire> lis_;
  bool ready_ = false;
};

class CompatBeep {
 public:
  void begin() { pinMode(WIO_BUZZER, OUTPUT); }
  void update() {}
  void tone(uint16_t freq, uint16_t dur) { ::tone(WIO_BUZZER, freq, dur); }
};

class CompatRtc {
 public:
  void SetTime(const RTC_TimeTypeDef* t) {
    if (!t) return;
    tm_.Hours = t->Hours;
    tm_.Minutes = t->Minutes;
    tm_.Seconds = t->Seconds;
    lastSyncMs_ = millis();
  }

  void SetDate(const RTC_DateTypeDef* d) {
    if (!d) return;
    dt_.WeekDay = d->WeekDay;
    dt_.Month = d->Month;
    dt_.Date = d->Date;
    dt_.Year = d->Year;
    lastSyncMs_ = millis();
  }

  void GetTime(RTC_TimeTypeDef* t) {
    if (!t) return;
    refreshNow();
    *t = tm_;
  }

  void GetDate(RTC_DateTypeDef* d) {
    if (!d) return;
    refreshNow();
    *d = dt_;
  }

 private:
  void refreshNow() {
    uint32_t now = millis();
    uint32_t elapsed = (now - lastSyncMs_) / 1000;
    if (elapsed == 0) return;
    lastSyncMs_ += elapsed * 1000;
    while (elapsed--) {
      tm_.Seconds++;
      if (tm_.Seconds < 60) continue;
      tm_.Seconds = 0;
      tm_.Minutes++;
      if (tm_.Minutes < 60) continue;
      tm_.Minutes = 0;
      tm_.Hours++;
      if (tm_.Hours < 24) continue;
      tm_.Hours = 0;
      dt_.WeekDay = (dt_.WeekDay + 1) % 7;
      dt_.Date++;
      if (dt_.Date > 31) {
        dt_.Date = 1;
        dt_.Month++;
        if (dt_.Month > 12) {
          dt_.Month = 1;
          dt_.Year++;
        }
      }
    }
  }

  RTC_TimeTypeDef tm_ = {0, 0, 0};
  RTC_DateTypeDef dt_ = {0, 1, 1, 2024};
  uint32_t lastSyncMs_ = 0;
};

class CompatAxp {
 public:
  void ScreenBreath(uint8_t v) {
    brightness_ = v;
    digitalWrite(LCD_BACKLIGHT, v > 0 ? HIGH : LOW);
  }
  void SetLDO2(bool on) { digitalWrite(LCD_BACKLIGHT, on ? HIGH : LOW); }
  float GetVBusVoltage() const { return 0.0f; }
  float GetBatVoltage() const { return 0.0f; }
  float GetBatCurrent() const { return 0.0f; }
  float GetTempInAXP192() const { return 0.0f; }
  uint8_t GetBtnPress() {
    bool now = (digitalRead(WIO_KEY_C) == LOW);
    uint8_t code = (!prevC_ && now) ? 0x02 : 0x00;
    prevC_ = now;
    return code;
  }
  void PowerOff() { digitalWrite(LCD_BACKLIGHT, LOW); }

 private:
  bool prevC_ = false;
  uint8_t brightness_ = 100;
};

struct M5Compat {
  TFT_eSPI Lcd;
  CompatImu Imu;
  CompatBeep Beep;
  CompatAxp Axp;
  CompatRtc Rtc;
  CompatButton BtnA = CompatButton(WIO_KEY_A);
  CompatButton BtnB = CompatButton(WIO_KEY_B);

  void begin() {
    pinMode(LCD_BACKLIGHT, OUTPUT);
    digitalWrite(LCD_BACKLIGHT, HIGH);
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, LOW);
    Lcd.begin();
    Lcd.setRotation(0);
    Imu.Init();
    Beep.begin();
    BtnA.begin();
    BtnB.begin();
  }

  void update() {
    BtnA.update();
    BtnB.update();
  }
};

class ESPClass {
 public:
  uint32_t getFreeHeap() const { return 65536; }
  void restart() {
    while (true) {
      delay(1000);
    }
  }
};

extern M5Compat M5;
extern ESPClass ESP;

// Wio Terminal has ~80KB free heap after BLE/FreeRTOS, so a 320x240 16-bit
// sprite (150KB) cannot be allocated. Drop to 8bpp RGB332 (~77KB), or fall
// back to 4bpp with a curated palette (~38KB) if 8bpp is also too tight.
// Either way, pushSprite() runs once per frame so the user never sees the
// intermediate "clear → redraw" flashes that direct-to-LCD produced.
class TFT_eSpriteCompat : public TFT_eSprite {
 public:
  TFT_eSpriteCompat(TFT_eSPI* parent) : TFT_eSprite(parent), parent_(parent) {}

  void* createSprite(int16_t w, int16_t h, uint8_t frames = 1) {
    // Seeed_Arduino_LCD only supports 1 / 8 / 16 bpp (no palette mode).
    // 8bpp is the realistic max for Wio: 320*240 = 76 800 bytes.
    setColorDepth(8);
    void* p = TFT_eSprite::createSprite(w, h, frames);
    if (p) {
      Serial.printf("[spr] %dx%d sprite OK at 8bpp (%lu bytes)\n",
                    (int)w, (int)h, (unsigned long)(w * h));
      return p;
    }
    // Emergency: 1bpp mono (~9.6KB) so the user still sees *something*
    // instead of a black screen if the heap is exhausted.
    setColorDepth(1);
    p = TFT_eSprite::createSprite(w, h, frames);
    if (p) {
      Serial.printf("[spr] %dx%d sprite OK at 1bpp (mono)\n", (int)w, (int)h);
      return p;
    }
    Serial.println("[spr] createSprite FAILED — screen will be blank");
    return nullptr;
  }

 private:
  TFT_eSPI* parent_;
};
#define TFT_eSprite TFT_eSpriteCompat

static const int ESP_MAC_BT = 0;

inline void esp_read_mac(uint8_t* mac, int) {
  if (!mac) return;
  uint32_t chip = (uint32_t)analogRead(WIO_LIGHT) << 16 | (uint32_t)micros();
  mac[0] = 0x02;
  mac[1] = 0x00;
  mac[2] = (chip >> 24) & 0xFF;
  mac[3] = (chip >> 16) & 0xFF;
  mac[4] = (chip >> 8) & 0xFF;
  mac[5] = chip & 0xFF;
}

#else

#include_next <M5StickCPlus.h>

#endif

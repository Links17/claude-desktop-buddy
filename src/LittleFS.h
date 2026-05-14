#pragma once

#if defined(WT_WIO_TERMINAL)

#include <SPI.h>
#include <Seeed_Arduino_FS.h>

class LittleFSCompat {
 public:
  bool begin(bool formatOnFail = false) {
    (void)formatOnFail;
    if (started_) return true;
    started_ = SD.begin();
    return started_;
  }

  File open(const char* path) {
    if (!begin(false)) return File();
    return SD.open(path);
  }

  File open(const char* path, uint8_t mode) {
    if (!begin(false)) return File();
    return SD.open(path, mode);
  }

  File open(const char* path, const char* mode) {
    if (!begin(false)) return File();
    return SD.open(path, mode);
  }

  bool exists(const char* path) {
    if (!begin(false)) return false;
    return SD.exists(path);
  }

  bool mkdir(const char* path) {
    if (!begin(false)) return false;
    return SD.mkdir(path);
  }

  bool rmdir(const char* path) {
    if (!begin(false)) return false;
    return SD.rmdir(path);
  }

  bool remove(const char* path) {
    if (!begin(false)) return false;
    return SD.remove(path);
  }

  bool format() { return false; }

  uint32_t totalBytes() const { return 16UL * 1024UL * 1024UL; }
  uint32_t usedBytes() const { return 0; }

 private:
  bool started_ = false;
};

extern LittleFSCompat LittleFS;

#else

#include_next <LittleFS.h>

#endif

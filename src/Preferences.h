#pragma once

#if defined(WT_WIO_TERMINAL)

#include <Arduino.h>

class Preferences {
 public:
  bool begin(const char* ns, bool readOnly = false) {
    strncpy(namespace_, ns ? ns : "default", sizeof(namespace_) - 1);
    namespace_[sizeof(namespace_) - 1] = 0;
    readOnly_ = readOnly;
    return true;
  }

  void end() {}

  void clear() {
    if (readOnly_) return;
    for (size_t i = 0; i < kMaxEntries; i++) {
      if (entries_[i].used && strcmp(entries_[i].ns, namespace_) == 0) entries_[i].used = false;
    }
  }

  uint32_t getUInt(const char* key, uint32_t def = 0) {
    Entry* v = get(key);
    if (!v || v->len != sizeof(uint32_t)) return def;
    uint32_t out;
    memcpy(&out, v->data, sizeof(out));
    return out;
  }

  uint16_t getUShort(const char* key, uint16_t def = 0) {
    Entry* v = get(key);
    if (!v || v->len != sizeof(uint16_t)) return def;
    uint16_t out;
    memcpy(&out, v->data, sizeof(out));
    return out;
  }

  uint8_t getUChar(const char* key, uint8_t def = 0) {
    Entry* v = get(key);
    if (!v || v->len != sizeof(uint8_t)) return def;
    return v->data[0];
  }

  bool getBool(const char* key, bool def = false) {
    return getUChar(key, def ? 1 : 0) != 0;
  }

  size_t getBytes(const char* key, void* out, size_t len) {
    if (!out || len == 0) return 0;
    Entry* v = get(key);
    if (!v) return 0;
    size_t n = len < v->len ? len : v->len;
    memcpy(out, v->data, n);
    return n;
  }

  size_t getString(const char* key, char* out, size_t maxLen) {
    if (!out || maxLen == 0) return 0;
    Entry* v = get(key);
    if (!v) {
      out[0] = 0;
      return 0;
    }
    size_t n = (maxLen - 1) < v->len ? (maxLen - 1) : v->len;
    memcpy(out, v->data, n);
    out[n] = 0;
    return n;
  }

  size_t putUInt(const char* key, uint32_t v) { return putRaw(key, &v, sizeof(v)); }
  size_t putUShort(const char* key, uint16_t v) { return putRaw(key, &v, sizeof(v)); }
  size_t putUChar(const char* key, uint8_t v) { return putRaw(key, &v, sizeof(v)); }
  size_t putBool(const char* key, bool v) {
    uint8_t b = v ? 1 : 0;
    return putRaw(key, &b, sizeof(b));
  }

  size_t putBytes(const char* key, const void* data, size_t len) { return putRaw(key, data, len); }

  size_t putString(const char* key, const char* s) {
    if (!s) s = "";
    return putRaw(key, s, strlen(s));
  }

 private:
  enum {
    kMaxEntries = 64,
    kMaxKeyLen = 32,
    kMaxNsLen = 32,
    kMaxDataLen = 128
  };

 public:
  struct Entry {
    bool used;
    char ns[kMaxNsLen];
    char key[kMaxKeyLen];
    uint16_t len;
    uint8_t data[kMaxDataLen];
  };

 private:
  Entry* get(const char* key) {
    const char* k = key ? key : "";
    for (size_t i = 0; i < kMaxEntries; i++) {
      if (!entries_[i].used) continue;
      if (strcmp(entries_[i].ns, namespace_) == 0 && strcmp(entries_[i].key, k) == 0) return &entries_[i];
    }
    return nullptr;
  }

  Entry* getOrCreate(const char* key) {
    Entry* found = get(key);
    if (found) return found;
    const char* k = key ? key : "";
    for (size_t i = 0; i < kMaxEntries; i++) {
      if (entries_[i].used) continue;
      entries_[i].used = true;
      strncpy(entries_[i].ns, namespace_, kMaxNsLen - 1);
      strncpy(entries_[i].key, k, kMaxKeyLen - 1);
      entries_[i].len = 0;
      return &entries_[i];
    }
    return nullptr;
  }

  size_t putRaw(const char* key, const void* data, size_t len) {
    if (readOnly_ || !data) return 0;
    Entry* e = getOrCreate(key);
    if (!e) return 0;
    if (len > kMaxDataLen) len = kMaxDataLen;
    if (len > 0) memcpy(e->data, data, len);
    e->len = (uint16_t)len;
    return e->len;
  }

  static Entry entries_[kMaxEntries];
  char namespace_[kMaxNsLen] = "default";
  bool readOnly_ = false;
};

#else

#include_next <Preferences.h>

#endif

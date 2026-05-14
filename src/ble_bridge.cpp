#include "ble_bridge.h"
#if defined(WT_WIO_TERMINAL)
#include <Arduino.h>
#include <string.h>
#include "seeed_rpcUnified.h"
#include "rtl_ble/ble_unified.h"

static const size_t RX_CAP = 2048;
static uint8_t  rxBuf[RX_CAP];
static volatile size_t rxHead = 0;
static volatile size_t rxTail = 0;
static volatile bool connected = false;
static volatile bool secure = false;
static volatile uint32_t passkey = 0;
static volatile uint16_t mtu = 23;
static uint8_t g_connId = 0xFF;
static uint8_t g_appId = 0;
static uint8_t g_serviceHandle = 0;
static uint16_t g_txCharHandle = 0;
static uint16_t g_rxCharHandle = 0;
static uint16_t g_cccdHandle = 0;
static bool g_notifyEnabled = false;

static void rxPush(const uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; i++) {
    size_t next = (rxHead + 1) % RX_CAP;
    if (next == rxTail) return;
    rxBuf[rxHead] = p[i];
    rxHead = next;
  }
}

static uint8_t toNibble(char c) {
  if (c >= '0' && c <= '9') return (uint8_t)(c - '0');
  if (c >= 'a' && c <= 'f') return (uint8_t)(c - 'a' + 10);
  if (c >= 'A' && c <= 'F') return (uint8_t)(c - 'A' + 10);
  return 0;
}

static void uuidToBytes(const char* uuidStr, uint8_t out[16]) {
  uint8_t tmp[32];
  uint8_t n = 0;
  for (const char* p = uuidStr; *p && n < 32; p++) {
    if (*p == '-') continue;
    tmp[n++] = toNibble(*p);
  }
  for (uint8_t i = 0; i < 16; i++) out[i] = (uint8_t)((tmp[i * 2] << 4) | tmp[i * 2 + 1]);
}

static void setAdvData(const char* name) {
  uint8_t nus[16];
  uuidToBytes("6e400001-b5a3-f393-e0a9-e50e24dcca9e", nus);

  uint8_t adv[31];
  uint8_t i = 0;
  adv[i++] = 0x02;
  adv[i++] = GAP_ADTYPE_FLAGS;
  adv[i++] = GAP_ADTYPE_FLAGS_GENERAL | GAP_ADTYPE_FLAGS_BREDR_NOT_SUPPORTED;
  adv[i++] = 17;
  adv[i++] = GAP_ADTYPE_128BIT_COMPLETE;
  memcpy(&adv[i], nus, 16);
  i += 16;
  le_adv_set_param(GAP_PARAM_ADV_DATA, i, adv);

  uint8_t scan[31];
  i = 0;
  size_t nameLen = strlen(name);
  if (nameLen > 28) nameLen = 28;
  scan[i++] = (uint8_t)(nameLen + 1);
  scan[i++] = GAP_ADTYPE_LOCAL_NAME_COMPLETE;
  memcpy(&scan[i], name, nameLen);
  i += nameLen;
  le_adv_set_param(GAP_PARAM_SCAN_RSP_DATA, i, scan);
}

static void handleGapMsg(T_IO_MSG* p_gap_msg) {
  T_LE_GAP_MSG gap_msg;
  memcpy(&gap_msg, &p_gap_msg->u.param, sizeof(p_gap_msg->u.param));
  switch (p_gap_msg->subtype) {
    case GAP_MSG_LE_CONN_STATE_CHANGE: {
      uint8_t conn_id = gap_msg.msg_data.gap_conn_state_change.conn_id;
      T_GAP_CONN_STATE st = (T_GAP_CONN_STATE)gap_msg.msg_data.gap_conn_state_change.new_state;
      if (st == GAP_CONN_STATE_CONNECTED) {
        connected = true;
        g_connId = conn_id;
      } else if (st == GAP_CONN_STATE_DISCONNECTED) {
        connected = false;
        secure = false;
        passkey = 0;
        g_connId = 0xFF;
        g_notifyEnabled = false;
        mtu = 23;
        le_adv_start();
      }
      break;
    }
    case GAP_MSG_LE_AUTHEN_STATE_CHANGE: {
      uint16_t cause = gap_msg.msg_data.gap_authen_state.status;
      secure = (cause == GAP_SUCCESS);
      passkey = 0;
      break;
    }
    case GAP_MSG_LE_BOND_PASSKEY_DISPLAY:
    case GAP_MSG_LE_BOND_USER_CONFIRMATION: {
      uint8_t conn_id = gap_msg.msg_data.gap_bond_user_conf.conn_id;
      uint32_t display_value = 0;
      le_bond_get_display_key(conn_id, &display_value);
      passkey = display_value;
      le_bond_user_confirm(conn_id, GAP_CFM_CAUSE_ACCEPT);
      break;
    }
    case GAP_MSG_LE_BOND_PASSKEY_INPUT: {
      uint8_t conn_id = gap_msg.msg_data.gap_bond_passkey_display.conn_id;
      uint32_t display_value = 0;
      le_bond_get_display_key(conn_id, &display_value);
      passkey = display_value;
      le_bond_passkey_display_confirm(conn_id, GAP_CFM_CAUSE_ACCEPT);
      break;
    }
    case GAP_MSG_LE_BOND_JUST_WORK: {
      uint8_t conn_id = gap_msg.msg_data.gap_bond_just_work_conf.conn_id;
      le_bond_just_work_confirm(conn_id, GAP_CFM_CAUSE_ACCEPT);
      break;
    }
    case GAP_MSG_LE_CONN_MTU_INFO: {
      mtu = gap_msg.msg_data.gap_conn_mtu_info.mtu_size;
      break;
    }
    default:
      break;
  }
}

static T_APP_RESULT serverCallback(T_SERVER_ID service_id, void* p_para) {
  (void)service_id;
  ble_service_cb_data_t* cb = (ble_service_cb_data_t*)p_para;
  if (!cb) return APP_RESULT_SUCCESS;
  switch (cb->event) {
    case SERVICE_CALLBACK_TYPE_INDIFICATION_NOTIFICATION:
      if (cb->attrib_handle == g_cccdHandle) {
        g_notifyEnabled = (cb->cb_data_context.cccd_update_data.cccbits & GATT_CLIENT_CHAR_CONFIG_NOTIFY) != 0;
      }
      break;
    case SERVICE_CALLBACK_TYPE_WRITE_CHAR_VALUE:
      if (cb->attrib_handle == g_rxCharHandle) {
        uint16_t n = cb->cb_data_context.write_data.length;
        uint8_t* p = cb->cb_data_context.write_data.p_value;
        if (p && n > 0) rxPush(p, n);
      }
      break;
    default:
      break;
  }
  return APP_RESULT_SUCCESS;
}

void bleInit(const char* deviceName) {
  connected = false;
  secure = false;
  passkey = 0;
  g_connId = 0xFF;
  g_notifyEnabled = false;

  ble_init();
  ble_server_init(BLE_SERVER_MAX_APPS);
  le_register_msg_handler(handleGapMsg);
  le_register_gatts_cb(serverCallback);

  setAdvData(deviceName);

  ble_service_t svc = {};
  svc.uuid_length = UUID_128BIT_SIZE;
  uuidToBytes("6e400001-b5a3-f393-e0a9-e50e24dcca9e", svc.uuid);
  svc.is_primary = true;
  g_appId = ble_create_service(svc);

  ble_char_t tx = {};
  tx.uuid_length = UUID_128BIT_SIZE;
  uuidToBytes("6e400003-b5a3-f393-e0a9-e50e24dcca9e", tx.uuid);
  tx.properties = GATT_CHAR_PROP_NOTIFY;
  tx.permissions = GATT_PERM_READ;
  g_txCharHandle = ble_create_char(g_appId, tx);

  uint16_t cccdDefault = 0x0000;
  ble_desc_t cccd = {};
  cccd.flags = ATTRIB_FLAG_CCCD_APPL;
  cccd.uuid_length = UUID_16BIT_SIZE;
  uint16_t cccdUuid = 0x2902;
  memcpy(cccd.uuid, &cccdUuid, 2);
  cccd.p_value = (uint8_t*)&cccdDefault;
  cccd.vlaue_length = 2;
  cccd.permissions = GATT_PERM_READ | GATT_PERM_WRITE;
  g_cccdHandle = ble_create_desc(g_appId, g_txCharHandle, cccd);

  ble_char_t rx = {};
  rx.uuid_length = UUID_128BIT_SIZE;
  uuidToBytes("6e400002-b5a3-f393-e0a9-e50e24dcca9e", rx.uuid);
  rx.properties = GATT_CHAR_PROP_WRITE | GATT_CHAR_PROP_WRITE_NO_RSP;
  rx.permissions = GATT_PERM_WRITE;
  g_rxCharHandle = ble_create_char(g_appId, rx);

  g_serviceHandle = ble_service_start(g_appId);
  ble_start();
  le_adv_start();
}

bool bleConnected() { return connected; }
bool bleSecure() { return secure; }
uint32_t blePasskey() { return passkey; }
void bleClearBonds() { le_bond_clear_all_keys(); }

size_t bleAvailable() {
  return (rxHead + RX_CAP - rxTail) % RX_CAP;
}

int bleRead() {
  if (rxHead == rxTail) return -1;
  int b = rxBuf[rxTail];
  rxTail = (rxTail + 1) % RX_CAP;
  return b;
}

size_t bleWrite(const uint8_t* data, size_t len) {
  if (!data || len == 0 || !connected || !g_notifyEnabled) return 0;
  size_t chunk = mtu > 3 ? mtu - 3 : 20;
  if (chunk > 180) chunk = 180;
  size_t sent = 0;
  while (sent < len) {
    uint16_t n = (uint16_t)((len - sent) > chunk ? chunk : (len - sent));
    server_send_data(g_connId, g_serviceHandle, g_txCharHandle, (uint8_t*)(data + sent), n, GATT_PDU_TYPE_ANY);
    sent += n;
    delay(2);
  }
  return sent;
}

#else
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLESecurity.h>
#include <BLE2902.h>
#include <Arduino.h>
#include <string.h>

// Nordic UART Service UUIDs — every BLE serial example uses these, so
// existing tools (nRF Connect, bluefy, Web Bluetooth examples) can talk to
// us without custom UUIDs.
#define NUS_SERVICE_UUID "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define NUS_RX_UUID      "6e400002-b5a3-f393-e0a9-e50e24dcca9e"
#define NUS_TX_UUID      "6e400003-b5a3-f393-e0a9-e50e24dcca9e"

// Incoming bytes are buffered in a simple ring for bleRead()/bleAvailable().
// Sized to hold a transcript snapshot JSON plus headroom; the GATT layer
// will flow-control if we fall behind.
static const size_t RX_CAP = 2048;
static uint8_t  rxBuf[RX_CAP];
static volatile size_t rxHead = 0;
static volatile size_t rxTail = 0;

static BLEServer*         server = nullptr;
static BLECharacteristic* txChar = nullptr;
static BLECharacteristic* rxChar = nullptr;
static volatile bool      connected = false;
static volatile bool      secure = false;
static volatile uint32_t  passkey = 0;
static volatile uint16_t  mtu = 23;

static void rxPush(const uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; i++) {
    size_t next = (rxHead + 1) % RX_CAP;
    if (next == rxTail) return;  // full — drop (upstream should keep up)
    rxBuf[rxHead] = p[i];
    rxHead = next;
  }
}

class RxCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) override {
    std::string v = c->getValue();
    if (!v.empty()) rxPush((const uint8_t*)v.data(), v.size());
  }
};

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* s) override {
    connected = true;
    Serial.println("[ble] connected");
  }
  void onDisconnect(BLEServer* s) override {
    connected = false;
    secure = false;
    passkey = 0;
    mtu = 23;
    Serial.println("[ble] disconnected");
    // Restart advertising so the next client can find us.
    BLEDevice::startAdvertising();
  }
  void onMtuChanged(BLEServer*, esp_ble_gatts_cb_param_t* param) override {
    mtu = param->mtu.mtu;
    Serial.printf("[ble] mtu=%u\n", mtu);
  }
};

// LE Secure Connections, passkey-entry: we are DisplayOnly, the central
// is KeyboardOnly. The stack picks a random 6-digit passkey, calls
// onPassKeyNotify here, and the user types it on the desktop. main.cpp
// polls blePasskey() to render it.
class SecCallbacks : public BLESecurityCallbacks {
  uint32_t onPassKeyRequest() override { return 0; }
  bool onConfirmPIN(uint32_t) override { return false; }
  bool onSecurityRequest() override { return true; }
  void onPassKeyNotify(uint32_t pk) override {
    passkey = pk;
    Serial.printf("[ble] passkey %06lu\n", (unsigned long)pk);
  }
  void onAuthenticationComplete(esp_ble_auth_cmpl_t cmpl) override {
    passkey = 0;
    secure = cmpl.success;
    Serial.printf("[ble] auth %s\n", cmpl.success ? "ok" : "FAIL");
    if (!cmpl.success && server) server->disconnect(server->getConnId());
  }
};

void bleInit(const char* deviceName) {
  BLEDevice::init(deviceName);
  // Request the biggest MTU we can get. macOS negotiates to 185 typically.
  BLEDevice::setMTU(517);

  BLEDevice::setEncryptionLevel(ESP_BLE_SEC_ENCRYPT_MITM);
  BLEDevice::setSecurityCallbacks(new SecCallbacks());

  server = BLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());

  BLEService* svc = server->createService(NUS_SERVICE_UUID);

  txChar = svc->createCharacteristic(
    NUS_TX_UUID,
    BLECharacteristic::PROPERTY_NOTIFY
  );
  txChar->setAccessPermissions(ESP_GATT_PERM_READ_ENCRYPTED);
  BLE2902* cccd = new BLE2902();
  cccd->setAccessPermissions(ESP_GATT_PERM_READ_ENCRYPTED | ESP_GATT_PERM_WRITE_ENCRYPTED);
  txChar->addDescriptor(cccd);

  rxChar = svc->createCharacteristic(
    NUS_RX_UUID,
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
  );
  rxChar->setAccessPermissions(ESP_GATT_PERM_WRITE_ENCRYPTED);
  rxChar->setCallbacks(new RxCallbacks());

  svc->start();

  BLESecurity* sec = new BLESecurity();
  sec->setAuthenticationMode(ESP_LE_AUTH_REQ_SC_MITM_BOND);
  sec->setCapability(ESP_IO_CAP_OUT);
  sec->setKeySize(16);
  sec->setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
  sec->setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);

  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(NUS_SERVICE_UUID);
  adv->setScanResponse(true);
  adv->setMinPreferred(0x06);   // iOS-friendly connection interval
  adv->setMaxPreferred(0x12);
  BLEDevice::startAdvertising();
  Serial.printf("[ble] advertising as '%s'\n", deviceName);
}

bool bleConnected() { return connected; }
bool bleSecure()    { return secure; }
uint32_t blePasskey() { return passkey; }

void bleClearBonds() {
  int n = esp_ble_get_bond_device_num();
  if (n <= 0) return;
  esp_ble_bond_dev_t* list = (esp_ble_bond_dev_t*)malloc(n * sizeof(esp_ble_bond_dev_t));
  if (!list) return;
  esp_ble_get_bond_device_list(&n, list);
  for (int i = 0; i < n; i++) esp_ble_remove_bond_device(list[i].bd_addr);
  free(list);
  Serial.printf("[ble] cleared %d bond(s)\n", n);
}

size_t bleAvailable() {
  return (rxHead + RX_CAP - rxTail) % RX_CAP;
}

int bleRead() {
  if (rxHead == rxTail) return -1;
  int b = rxBuf[rxTail];
  rxTail = (rxTail + 1) % RX_CAP;
  return b;
}

size_t bleWrite(const uint8_t* data, size_t len) {
  if (!connected || !txChar) return 0;
  // ATT notify payload is limited to (MTU - 3). macOS negotiates 185, so
  // the 182-byte chunk works there; use the live mtu so a peer that caps
  // at the 23-byte default doesn't get truncated notifies.
  size_t chunk = mtu > 3 ? mtu - 3 : 20;
  if (chunk > 180) chunk = 180;
  size_t sent = 0;
  while (sent < len) {
    size_t n = len - sent;
    if (n > chunk) n = chunk;
    txChar->setValue((uint8_t*)(data + sent), n);
    txChar->notify();
    sent += n;
    // Small yield so the BLE stack flushes before the next chunk.
    delay(4);
  }
  return sent;
}
#endif

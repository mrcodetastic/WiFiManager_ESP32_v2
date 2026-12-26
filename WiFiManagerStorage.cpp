/**
 * WiFiManagerStorage.cpp
 *
 * Native ESP-IDF NVS-backed persistence for WiFiManager.
 *
 * @license MIT
 */

#include "WiFiManagerStorage.h"

#include <cstdio>
#include <cstring>

#include <nvs_flash.h>

const char *WiFiManagerStorage::DEFAULT_NAMESPACE = CONFIG_WIFIMANAGER_NVS_NAMESPACE;
const uint32_t WiFiManagerStorage::SCHEMA_VERSION = 1;

WiFiManagerStorage::WiFiManagerStorage()
    : _handle(0), _ready(false), _lastError(ESP_OK) {
}

WiFiManagerStorage::~WiFiManagerStorage() {
  end();
}

bool WiFiManagerStorage::begin(const char *ns) {
  if (_ready) {
    return true;
  }

  const char *targetNs = (ns && ns[0] != '\0') ? ns : DEFAULT_NAMESPACE;
  esp_err_t err = nvs_open(targetNs, NVS_READWRITE, &_handle);
  if (err == ESP_ERR_NVS_NOT_INITIALIZED) {
    err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
      nvs_flash_erase();
      err = nvs_flash_init();
    }
    if (err == ESP_OK) {
      err = nvs_open(targetNs, NVS_READWRITE, &_handle);
    }
  }

  _lastError = err;
  if (err != ESP_OK) {
    _ready = false;
    return false;
  }

  _ready = true;

  uint32_t version = getSchemaVersion();
  if (version == 0) {
    setSchemaVersion(SCHEMA_VERSION);
  }

  return true;
}

void WiFiManagerStorage::end() {
  if (_ready) {
    nvs_close(_handle);
    _handle = 0;
    _ready = false;
  }
}

bool WiFiManagerStorage::isReady() const {
  return _ready;
}

esp_err_t WiFiManagerStorage::getLastError() const {
  return _lastError;
}

bool WiFiManagerStorage::readString(const char *key, std::string &out) {
  if (!_ready || !key) {
    return false;
  }
  size_t required = 0;
  esp_err_t err = nvs_get_str(_handle, key, nullptr, &required);
  if (err != ESP_OK) {
    _lastError = err;
    return false;
  }
  if (required <= 1) {
    out.clear();
    _lastError = ESP_OK;
    return true;
  }
  std::string buf(required, '\0');
  err = nvs_get_str(_handle, key, &buf[0], &required);
  _lastError = err;
  if (err != ESP_OK) {
    return false;
  }
  // Trim trailing null terminator included in required length.
  if (!buf.empty() && buf.back() == '\0') {
    buf.pop_back();
  }
  out = std::move(buf);
  return true;
}

bool WiFiManagerStorage::writeString(const char *key, const char *value) {
  if (!_ready || !key) {
    return false;
  }
  const char *val = value ? value : "";
  esp_err_t err = nvs_set_str(_handle, key, val);
  _lastError = err;
  return err == ESP_OK;
}

bool WiFiManagerStorage::removeKey(const char *key) {
  if (!_ready || !key) {
    return false;
  }
  esp_err_t err = nvs_erase_key(_handle, key);
  if (err == ESP_ERR_NVS_NOT_FOUND) {
    _lastError = ESP_OK;
    return true;
  }
  _lastError = err;
  return err == ESP_OK;
}

bool WiFiManagerStorage::commit() {
  if (!_ready) {
    return false;
  }
  esp_err_t err = nvs_commit(_handle);
  _lastError = err;
  return err == ESP_OK;
}

bool WiFiManagerStorage::hasCredentials() {
  std::string ssid;
  return readString("ssid", ssid) && !ssid.empty();
}

std::string WiFiManagerStorage::getSSIDStr() {
  std::string ssid;
  if (!readString("ssid", ssid)) {
    return std::string();
  }
  return ssid;
}

std::string WiFiManagerStorage::getPasswordStr() {
  std::string pass;
  if (!readString("pass", pass)) {
    return std::string();
  }
  return pass;
}

bool WiFiManagerStorage::saveCredentials(const char *ssid, const char *password) {
  if (!_ready || !ssid || ssid[0] == '\0') {
    return false;
  }
  bool ok = writeString("ssid", ssid);
  ok = writeString("pass", password ? password : "") && ok;
  ok = addNetwork(ssid, password ? password : "") && ok;
  return commit() && ok;
}

bool WiFiManagerStorage::clearCredentials() {
  if (!_ready) {
    return false;
  }
  bool ok = removeKey("ssid");
  ok = removeKey("pass") && ok;
  ok = clearNetworks() && ok;
  return commit() && ok;
}

std::string WiFiManagerStorage::networkKey(uint8_t index, const char *suffix) const {
  char buf[16];
  snprintf(buf, sizeof(buf), "net%u%s", static_cast<unsigned>(index), suffix);
  return std::string(buf);
}

bool WiFiManagerStorage::addNetwork(const char *ssid, const char *password) {
  if (!_ready || !ssid || ssid[0] == '\0') {
    return false;
  }

  const char *pass = password ? password : "";
  uint8_t count = getNetworkCount();
  if (count > MAX_NETWORKS) {
    count = MAX_NETWORKS;
  }

  // Deduplicate: if SSID is already stored, update its password in-place.
  for (uint8_t i = 0; i < count; i++) {
    if (getNetworkSSIDStr(i) == ssid) {
      std::string passKey = networkKey(i, "_pass");
      bool ok = writeString(passKey.c_str(), pass);
      return commit() && ok;
    }
  }

  if (count >= MAX_NETWORKS) {
    // Drop the oldest entry (index 0) and shift the rest down.
    for (uint8_t i = 1; i < MAX_NETWORKS; i++) {
      std::string s = getNetworkSSIDStr(i);
      std::string p = getNetworkPasswordStr(i);
      std::string dstSSID = networkKey(i - 1, "_ssid");
      std::string dstPass = networkKey(i - 1, "_pass");
      writeString(dstSSID.c_str(), s.c_str());
      writeString(dstPass.c_str(), p.c_str());
    }
    count = MAX_NETWORKS - 1;
  }

  std::string ssidKey = networkKey(count, "_ssid");
  std::string passKey = networkKey(count, "_pass");
  bool ok = writeString(ssidKey.c_str(), ssid);
  ok = writeString(passKey.c_str(), pass) && ok;
  esp_err_t err = nvs_set_u8(_handle, "net_count", static_cast<uint8_t>(count + 1));
  _lastError = err;
  ok = (err == ESP_OK) && ok;
  return commit() && ok;
}

uint8_t WiFiManagerStorage::getNetworkCount() {
  if (!_ready) {
    return 0;
  }
  uint8_t count = 0;
  esp_err_t err = nvs_get_u8(_handle, "net_count", &count);
  if (err != ESP_OK) {
    return 0;
  }
  return count > MAX_NETWORKS ? MAX_NETWORKS : count;
}

std::string WiFiManagerStorage::getNetworkSSIDStr(uint8_t index) {
  if (!_ready || index >= MAX_NETWORKS) {
    return std::string();
  }
  std::string out;
  std::string key = networkKey(index, "_ssid");
  if (!readString(key.c_str(), out)) {
    return std::string();
  }
  return out;
}

std::string WiFiManagerStorage::getNetworkPasswordStr(uint8_t index) {
  if (!_ready || index >= MAX_NETWORKS) {
    return std::string();
  }
  std::string out;
  std::string key = networkKey(index, "_pass");
  if (!readString(key.c_str(), out)) {
    return std::string();
  }
  return out;
}

bool WiFiManagerStorage::clearNetworks() {
  if (!_ready) {
    return false;
  }
  bool ok = true;
  for (uint8_t i = 0; i < MAX_NETWORKS; i++) {
    std::string ssidKey = networkKey(i, "_ssid");
    std::string passKey = networkKey(i, "_pass");
    ok = removeKey(ssidKey.c_str()) && ok;
    ok = removeKey(passKey.c_str()) && ok;
  }
  esp_err_t err = nvs_set_u8(_handle, "net_count", 0);
  _lastError = err;
  ok = (err == ESP_OK) && ok;
  return commit() && ok;
}

std::string WiFiManagerStorage::keyForParam(const char *id) const {
  // NVS keys are limited to 15 characters. FNV-1a 32-bit hash maps arbitrary
  // user-supplied parameter IDs to a fixed-length, deterministic 10-char key.
  uint32_t hash = 2166136261u;
  if (id) {
    for (size_t i = 0; id[i] != '\0'; i++) {
      hash ^= static_cast<uint8_t>(id[i]);
      hash *= 16777619u;
    }
  }
  char buf[16];
  snprintf(buf, sizeof(buf), "p_%08x", static_cast<unsigned int>(hash));
  return std::string(buf);
}

bool WiFiManagerStorage::saveParam(const char *id, const char *value) {
  if (!_ready || !id || id[0] == '\0') {
    return false;
  }
  std::string key = keyForParam(id);
  bool ok = writeString(key.c_str(), value ? value : "");
  return commit() && ok;
}

std::string WiFiManagerStorage::loadParamStr(const char *id, const char *defaultValue) {
  const char *def = defaultValue ? defaultValue : "";
  if (!_ready || !id || id[0] == '\0') {
    return std::string(def);
  }
  std::string out;
  std::string key = keyForParam(id);
  if (!readString(key.c_str(), out)) {
    return std::string(def);
  }
  return out;
}

bool WiFiManagerStorage::clearParam(const char *id) {
  if (!_ready || !id || id[0] == '\0') {
    return false;
  }
  std::string key = keyForParam(id);
  bool ok = removeKey(key.c_str());
  return commit() && ok;
}

bool WiFiManagerStorage::clearAll() {
  if (!_ready) {
    return false;
  }
  esp_err_t err = nvs_erase_all(_handle);
  _lastError = err;
  if (err != ESP_OK) {
    return false;
  }
  return commit();
}

uint32_t WiFiManagerStorage::getSchemaVersion() {
  if (!_ready) {
    return 0;
  }
  uint32_t version = 0;
  esp_err_t err = nvs_get_u32(_handle, "schema", &version);
  if (err != ESP_OK) {
    return 0;
  }
  return version;
}

bool WiFiManagerStorage::setSchemaVersion(uint32_t version) {
  if (!_ready) {
    return false;
  }
  esp_err_t err = nvs_set_u32(_handle, "schema", version);
  _lastError = err;
  if (err != ESP_OK) {
    return false;
  }
  return commit();
}

#ifdef ARDUINO
String WiFiManagerStorage::getSSID() {
  return String(getSSIDStr().c_str());
}

String WiFiManagerStorage::getPassword() {
  return String(getPasswordStr().c_str());
}

bool WiFiManagerStorage::saveCredentials(const String &ssid, const String &password) {
  return saveCredentials(ssid.c_str(), password.c_str());
}

bool WiFiManagerStorage::addNetwork(const String &ssid, const String &password) {
  return addNetwork(ssid.c_str(), password.c_str());
}

String WiFiManagerStorage::getNetworkSSID(uint8_t index) {
  return String(getNetworkSSIDStr(index).c_str());
}

String WiFiManagerStorage::getNetworkPassword(uint8_t index) {
  return String(getNetworkPasswordStr(index).c_str());
}

bool WiFiManagerStorage::saveParam(const String &id, const String &value) {
  return saveParam(id.c_str(), value.c_str());
}

String WiFiManagerStorage::loadParam(const String &id, const String &defaultValue) {
  return String(loadParamStr(id.c_str(), defaultValue.c_str()).c_str());
}

bool WiFiManagerStorage::clearParam(const String &id) {
  return clearParam(id.c_str());
}
#endif

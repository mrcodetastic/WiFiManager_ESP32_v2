#include "mocks/nvs.h"
#include "mocks/nvs_flash.h"

#include <cstring>
#include <map>
#include <string>

namespace {
struct NvsNamespace {
  std::map<std::string, std::string> strings;
  std::map<std::string, uint8_t> u8s;
  std::map<std::string, uint32_t> u32s;
};

bool g_initialized = true;
std::map<std::string, NvsNamespace> g_store;
std::map<nvs_handle_t, std::string> g_handles;
nvs_handle_t g_nextHandle = 1;
}  // namespace

extern "C" {

void mock_nvs_reset_all(bool initialized) {
  g_store.clear();
  g_handles.clear();
  g_nextHandle = 1;
  g_initialized = initialized;
}

esp_err_t nvs_flash_init(void) {
  g_initialized = true;
  return ESP_OK;
}

esp_err_t nvs_flash_erase(void) {
  g_store.clear();
  return ESP_OK;
}

esp_err_t nvs_open(const char *namespace_name, nvs_open_mode_t /*open_mode*/, nvs_handle_t *out_handle) {
  if (!g_initialized) {
    return ESP_ERR_NVS_NOT_INITIALIZED;
  }
  if (!namespace_name || !out_handle || std::strlen(namespace_name) > 15) {
    return ESP_FAIL;
  }
  nvs_handle_t h = g_nextHandle++;
  g_handles[h] = namespace_name;
  (void)g_store[namespace_name];
  *out_handle = h;
  return ESP_OK;
}

void nvs_close(nvs_handle_t handle) {
  g_handles.erase(handle);
}

esp_err_t nvs_commit(nvs_handle_t handle) {
  return g_handles.count(handle) ? ESP_OK : ESP_ERR_NVS_INVALID_HANDLE;
}

esp_err_t nvs_get_str(nvs_handle_t handle, const char *key, char *out_value, size_t *length) {
  auto it = g_handles.find(handle);
  if (it == g_handles.end()) return ESP_ERR_NVS_INVALID_HANDLE;
  auto &ns = g_store[it->second];
  auto kv = ns.strings.find(key);
  if (kv == ns.strings.end()) return ESP_ERR_NVS_NOT_FOUND;
  size_t req = kv->second.size() + 1;
  if (!out_value) {
    *length = req;
    return ESP_OK;
  }
  if (*length < req) {
    *length = req;
    return ESP_ERR_NVS_INVALID_LENGTH;
  }
  std::memcpy(out_value, kv->second.c_str(), req);
  *length = req;
  return ESP_OK;
}

esp_err_t nvs_set_str(nvs_handle_t handle, const char *key, const char *value) {
  auto it = g_handles.find(handle);
  if (it == g_handles.end()) return ESP_ERR_NVS_INVALID_HANDLE;
  if (!key || std::strlen(key) > 15) return ESP_FAIL;
  g_store[it->second].strings[key] = value ? value : "";
  return ESP_OK;
}

esp_err_t nvs_get_u8(nvs_handle_t handle, const char *key, uint8_t *out_value) {
  auto it = g_handles.find(handle);
  if (it == g_handles.end()) return ESP_ERR_NVS_INVALID_HANDLE;
  auto &ns = g_store[it->second];
  auto kv = ns.u8s.find(key);
  if (kv == ns.u8s.end()) return ESP_ERR_NVS_NOT_FOUND;
  *out_value = kv->second;
  return ESP_OK;
}

esp_err_t nvs_set_u8(nvs_handle_t handle, const char *key, uint8_t value) {
  auto it = g_handles.find(handle);
  if (it == g_handles.end()) return ESP_ERR_NVS_INVALID_HANDLE;
  if (!key || std::strlen(key) > 15) return ESP_FAIL;
  g_store[it->second].u8s[key] = value;
  return ESP_OK;
}

esp_err_t nvs_get_u32(nvs_handle_t handle, const char *key, uint32_t *out_value) {
  auto it = g_handles.find(handle);
  if (it == g_handles.end()) return ESP_ERR_NVS_INVALID_HANDLE;
  auto &ns = g_store[it->second];
  auto kv = ns.u32s.find(key);
  if (kv == ns.u32s.end()) return ESP_ERR_NVS_NOT_FOUND;
  *out_value = kv->second;
  return ESP_OK;
}

esp_err_t nvs_set_u32(nvs_handle_t handle, const char *key, uint32_t value) {
  auto it = g_handles.find(handle);
  if (it == g_handles.end()) return ESP_ERR_NVS_INVALID_HANDLE;
  if (!key || std::strlen(key) > 15) return ESP_FAIL;
  g_store[it->second].u32s[key] = value;
  return ESP_OK;
}

esp_err_t nvs_erase_key(nvs_handle_t handle, const char *key) {
  auto it = g_handles.find(handle);
  if (it == g_handles.end()) return ESP_ERR_NVS_INVALID_HANDLE;
  auto &ns = g_store[it->second];
  bool erased = (ns.strings.erase(key) > 0) || (ns.u8s.erase(key) > 0) || (ns.u32s.erase(key) > 0);
  return erased ? ESP_OK : ESP_ERR_NVS_NOT_FOUND;
}

esp_err_t nvs_erase_all(nvs_handle_t handle) {
  auto it = g_handles.find(handle);
  if (it == g_handles.end()) return ESP_ERR_NVS_INVALID_HANDLE;
  auto &ns = g_store[it->second];
  ns.strings.clear();
  ns.u8s.clear();
  ns.u32s.clear();
  return ESP_OK;
}

}  // extern "C"

#include <cassert>
#include <cstdio>
#include <string>

#include "WiFiManagerStorage.h"
#include "mocks/nvs.h"

#define TEST_CASE(name) \
  do { \
    printf("RUN  %s... ", #name); \
    name(); \
    printf("PASS\n"); \
  } while (0)

static void test_auto_init_and_schema() {
  mock_nvs_reset_all(false);  // Start uninitialized
  WiFiManagerStorage st;
  assert(!st.isReady());
  assert(st.begin());
  assert(st.isReady());
  assert(st.getLastError() == ESP_OK);
  assert(st.getSchemaVersion() == 1);
  assert(!st.hasCredentials());
}

static void test_credentials_save_load_clear() {
  mock_nvs_reset_all(true);
  WiFiManagerStorage st;
  assert(st.begin());

  assert(st.saveCredentials("StudioWiFi", "s3cr3tPass!"));
  assert(st.hasCredentials());
  assert(st.getSSIDStr() == "StudioWiFi");
  assert(st.getPasswordStr() == "s3cr3tPass!");
  assert(st.getNetworkCount() == 1);

  assert(st.clearCredentials());
  assert(!st.hasCredentials());
  assert(st.getNetworkCount() == 0);
}

static void test_multi_network_deduplication_and_ring_buffer() {
  mock_nvs_reset_all(true);
  WiFiManagerStorage st;
  assert(st.begin());

  assert(st.addNetwork("NetA", "passA1"));
  assert(st.addNetwork("NetB", "passB1"));
  // Re-adding NetA must update password in-place without creating a duplicate slot.
  assert(st.addNetwork("NetA", "passA2"));
  assert(st.getNetworkCount() == 2);
  assert(st.getNetworkSSIDStr(0) == "NetA");
  assert(st.getNetworkPasswordStr(0) == "passA2");
  assert(st.getNetworkSSIDStr(1) == "NetB");

  // Fill beyond MAX_NETWORKS (5) and verify oldest entry (NetA) is evicted.
  assert(st.addNetwork("NetC", "passC"));
  assert(st.addNetwork("NetD", "passD"));
  assert(st.addNetwork("NetE", "passE"));
  assert(st.getNetworkCount() == 5);
  assert(st.addNetwork("NetF", "passF"));
  assert(st.getNetworkCount() == 5);
  assert(st.getNetworkSSIDStr(0) == "NetB");
  assert(st.getNetworkSSIDStr(4) == "NetF");
}

static void test_custom_params_long_ids() {
  mock_nvs_reset_all(true);
  WiFiManagerStorage st;
  assert(st.begin());

  // Parameter IDs longer than NVS's 15-char key limit must hash deterministically.
  const char *longId = "very_long_mqtt_broker_hostname_parameter_id";
  assert(st.loadParamStr(longId, "default.local") == "default.local");
  assert(st.saveParam(longId, "broker.example.com"));
  assert(st.loadParamStr(longId, "default.local") == "broker.example.com");
  assert(st.clearParam(longId));
  assert(st.loadParamStr(longId, "default.local") == "default.local");
}

static void test_namespace_isolation_on_clear_all() {
  mock_nvs_reset_all(true);

  // Simulate unrelated application data in another NVS namespace.
  nvs_handle_t appHandle = 0;
  assert(nvs_open("app_cfg", NVS_READWRITE, &appHandle) == ESP_OK);
  assert(nvs_set_str(appHandle, "device_token", "keep-me-safe") == ESP_OK);
  assert(nvs_commit(appHandle) == ESP_OK);

  WiFiManagerStorage st;
  assert(st.begin());
  assert(st.saveCredentials("HomeAP", "12345678"));
  assert(st.saveParam("mqtt_port", "1883"));

  // Scoped clearAll() must wipe WiFiManager data while leaving app_cfg untouched.
  assert(st.clearAll());
  assert(!st.hasCredentials());
  assert(st.loadParamStr("mqtt_port", "") == "");

  char buf[32] = {0};
  size_t len = sizeof(buf);
  assert(nvs_get_str(appHandle, "device_token", buf, &len) == ESP_OK);
  assert(std::string(buf) == "keep-me-safe");
  nvs_close(appHandle);
}

int main() {
  TEST_CASE(test_auto_init_and_schema);
  TEST_CASE(test_credentials_save_load_clear);
  TEST_CASE(test_multi_network_deduplication_and_ring_buffer);
  TEST_CASE(test_custom_params_long_ids);
  TEST_CASE(test_namespace_isolation_on_clear_all);
  printf("All host unit tests passed!\n");
  return 0;
}

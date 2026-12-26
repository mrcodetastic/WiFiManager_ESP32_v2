/**
 * WiFiManagerStorage.h
 *
 * Native ESP-IDF NVS-backed persistence for WiFiManager.
 *
 * All data is stored in a dedicated NVS namespace so that erasing
 * WiFiManager data never touches application, BLE, or other subsystem data.
 * Compatible with ESP-IDF NVS Encryption when an encrypted NVS partition is
 * configured in sdkconfig.
 *
 * @license MIT
 */

#ifndef WiFiManagerStorage_h
#define WiFiManagerStorage_h

#include <cstdint>
#include <string>

#include <esp_err.h>
#include <nvs.h>

#ifdef ARDUINO
#include <Arduino.h>
#endif

#ifndef CONFIG_WIFIMANAGER_NVS_NAMESPACE
#define CONFIG_WIFIMANAGER_NVS_NAMESPACE "wifimgr"
#endif

#ifndef CONFIG_WIFIMANAGER_MAX_NETWORKS
#define CONFIG_WIFIMANAGER_MAX_NETWORKS 5
#endif

class WiFiManagerStorage {
  public:
    WiFiManagerStorage();
    ~WiFiManagerStorage();

    WiFiManagerStorage(const WiFiManagerStorage&) = delete;
    WiFiManagerStorage& operator=(const WiFiManagerStorage&) = delete;

    /**
     * Open the NVS namespace and initialise the schema version.
     * Safe to call more than once.
     */
    bool begin(const char *ns = nullptr);

    void end();

    bool isReady() const;
    esp_err_t getLastError() const;

    // Native C++ / ESP-IDF API (zero Arduino dependency)
    bool hasCredentials();
    std::string getSSIDStr();
    std::string getPasswordStr();
    bool saveCredentials(const char *ssid, const char *password);
    bool clearCredentials();

    // Multiple saved networks (deduplicated by SSID)
    bool addNetwork(const char *ssid, const char *password);
    uint8_t getNetworkCount();
    std::string getNetworkSSIDStr(uint8_t index);
    std::string getNetworkPasswordStr(uint8_t index);
    bool clearNetworks();

    // Custom parameters
    bool saveParam(const char *id, const char *value);
    std::string loadParamStr(const char *id, const char *defaultValue = "");
    bool clearParam(const char *id);

    /**
     * Clear only the WiFiManager NVS namespace. Application data in other
     * namespaces is left untouched.
     */
    bool clearAll();

    uint32_t getSchemaVersion();
    bool setSchemaVersion(uint32_t version);

#ifdef ARDUINO
    // Arduino String convenience overloads (100% backwards-compatible)
    String getSSID();
    String getPassword();
    bool saveCredentials(const String &ssid, const String &password);

    bool addNetwork(const String &ssid, const String &password);
    String getNetworkSSID(uint8_t index);
    String getNetworkPassword(uint8_t index);

    bool saveParam(const String &id, const String &value);
    String loadParam(const String &id, const String &defaultValue = "");
    bool clearParam(const String &id);
#endif

  private:
    nvs_handle_t _handle;
    bool _ready;
    esp_err_t _lastError;

    bool readString(const char *key, std::string &out);
    bool writeString(const char *key, const char *value);
    bool removeKey(const char *key);
    bool commit();

    std::string keyForParam(const char *id) const;
    std::string networkKey(uint8_t index, const char *suffix) const;

    static const char *DEFAULT_NAMESPACE;
    static const uint32_t SCHEMA_VERSION;
    static const uint8_t MAX_NETWORKS = CONFIG_WIFIMANAGER_MAX_NETWORKS;
};

#endif

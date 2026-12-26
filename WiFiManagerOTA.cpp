/**
 * WiFiManagerOTA.cpp
 *
 * OTA firmware update handlers for WiFiManager (ESP32 / ESP-IDF 5.x).
 *
 * @license MIT
 */

#include "WiFiManager.h"

#if defined(ESP32)

// Called when /update is requested
void WiFiManager::handleUpdate() {
  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_VERBOSE, F("<- Handle update"));
  #endif
  if (!_otaEnabled) {
    server->send(404, FPSTR(HTTP_HEAD_CT2), FPSTR(S_notfound));
    return;
  }
  if (!handleRequest()) return;
  if (_otaRequireAuth && !_authEnabled) {
    server->send(403, FPSTR(HTTP_HEAD_CT2), F("OTA requires authentication. Call setAuth() first."));
    return;
  }
  if (captivePortal()) return;
  String page = getHTTPHead(_title, FPSTR(C_update));
  String str = FPSTR(HTTP_ROOT_MAIN);
  str.replace(FPSTR(T_t), _title);
  str.replace(FPSTR(T_v), configPortalActive ? _apName : (getWiFiHostname() + " - " + WiFi.localIP().toString()));
  page += str;

  String updateForm = FPSTR(HTTP_UPDATE);
  updateForm.replace("<input type='file'", getCSRFInput() + "<input type='file'");
  page += updateForm;
  if (_showBack) page += FPSTR(HTTP_BACKBTN);
  page += getHTTPEnd();

  HTTPSend(page);
}

// upload via /u POST
void WiFiManager::handleUpdating() {
  bool error = false;
  unsigned long _configPortalTimeoutSAV = _configPortalTimeout;
  _configPortalTimeout = 0;

  HTTPUpload& upload = server->upload();

  // UPLOAD START
  if (upload.status == UPLOAD_FILE_START) {
    _otaRejected = false;
    if (!_otaEnabled) {
      DEBUG_WM(WM_DEBUG_ERROR, F("[OTA] rejected: OTA is disabled"));
      _otaRejected = true;
      error = true;
      _configPortalTimeout = _configPortalTimeoutSAV;
      return;
    }
    if ((_otaRequireAuth && !_authEnabled) ||
        (_authEnabled && !server->authenticate(_authUser.c_str(), _authPass.c_str()))) {
      DEBUG_WM(WM_DEBUG_ERROR, F("[OTA] rejected: authentication required"));
      _otaRejected = true;
      error = true;
      _configPortalTimeout = _configPortalTimeoutSAV;
      return;
    }
    if (!validateCSRF()) {
      DEBUG_WM(WM_DEBUG_ERROR, F("[OTA] rejected: invalid CSRF token"));
      _otaRejected = true;
      error = true;
      _configPortalTimeout = _configPortalTimeoutSAV;
      return;
    }
    if (_otaExpectedSha256 != "") {
      mbedtls_sha256_init(&_otaSha256);
      mbedtls_sha256_starts(&_otaSha256, 0);
      _otaSha256Active = true;
    }

    if (_preotaupdatecallback != NULL) {
      _preotaupdatecallback();
    }

    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(WM_DEBUG_VERBOSE, "[OTA] Update file: ", upload.filename.c_str());
    #endif

    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
      #ifdef WM_DEBUG_LEVEL
      DEBUG_WM(WM_DEBUG_ERROR, F("[ERROR] OTA Update ERROR"), Update.getError());
      #endif
      error = true;
      if (_otaSha256Active) {
        mbedtls_sha256_free(&_otaSha256);
        _otaSha256Active = false;
      }
      Update.end();
    }
  }
  // UPLOAD WRITE
  else if (upload.status == UPLOAD_FILE_WRITE) {
    if (_otaRejected) {
      return;
    }
    if (_otaSha256Active) {
      mbedtls_sha256_update(&_otaSha256, upload.buf, upload.currentSize);
    }
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      #ifdef WM_DEBUG_LEVEL
      DEBUG_WM(WM_DEBUG_ERROR, F("[ERROR] OTA Update WRITE ERROR"), Update.getError());
      #endif
      error = true;
    }
  }
  // UPLOAD FILE END
  else if (upload.status == UPLOAD_FILE_END) {
    if (_otaRejected) {
      return;
    }
    if (_otaSha256Active) {
      unsigned char hash[32];
      mbedtls_sha256_finish(&_otaSha256, hash);
      mbedtls_sha256_free(&_otaSha256);
      _otaSha256Active = false;
      String actual;
      actual.reserve(64);
      for (int i = 0; i < 32; i++) {
        char hex[3];
        snprintf(hex, sizeof(hex), "%02x", hash[i]);
        actual += hex;
      }
      String expected = _otaExpectedSha256;
      expected.toLowerCase();
      if (!constantTimeEquals(actual, expected)) {
        DEBUG_WM(WM_DEBUG_ERROR, F("[OTA] SHA-256 mismatch"));
        Update.abort();
        error = true;
        _otaRejected = true;
        _configPortalTimeout = _configPortalTimeoutSAV;
        return;
      }
    }
    if (Update.end(true)) {
      #ifdef WM_DEBUG_LEVEL
      DEBUG_WM(WM_DEBUG_VERBOSE, F("[OTA] OTA FILE END bytes: "), upload.totalSize);
      #endif
    } else {
      error = true;
    }
  }
  // UPLOAD ABORT
  else if (upload.status == UPLOAD_FILE_ABORTED) {
    if (_otaSha256Active) {
      mbedtls_sha256_free(&_otaSha256);
      _otaSha256Active = false;
    }
    Update.end();
    DEBUG_WM(F("[OTA] Update was aborted"));
    error = true;
  }

  if (error) {
    _configPortalTimeout = _configPortalTimeoutSAV;
  }
  vTaskDelay(0);
}

// upload and ota done, show status
void WiFiManager::handleUpdateDone() {
  DEBUG_WM(WM_DEBUG_VERBOSE, F("<- Handle update done"));
  if (!handleRequest()) return;

  String page = getHTTPHead(FPSTR(S_options), FPSTR(C_update));
  String str  = FPSTR(HTTP_ROOT_MAIN);
  str.replace(FPSTR(T_t), _title);
  str.replace(FPSTR(T_v), configPortalActive ? _apName : WiFi.localIP().toString());
  page += str;

  if (_otaRejected) {
    page += FPSTR(HTTP_UPDATE_FAIL);
    page += F("OTA rejected: authentication, CSRF, or SHA-256 validation failed.");
    DEBUG_WM(F("[OTA] update rejected"));
  } else if (Update.hasError()) {
    page += FPSTR(HTTP_UPDATE_FAIL);
    page += "OTA Error: " + String(Update.errorString());
    DEBUG_WM(F("[OTA] update failed"));
  } else {
    page += FPSTR(HTTP_UPDATE_SUCCESS);
    DEBUG_WM(F("[OTA] update ok"));
  }
  page += getHTTPEnd();

  HTTPSend(page);

  if (!_otaRejected && !Update.hasError()) {
    // Defer reboot so the HTTP response flushes cleanly without blocking the loop.
    _pendingReboot = true;
    _rebootAtUs = esp_timer_get_time() + 1000000ULL;
  }
  _otaRejected = false;
}

#endif

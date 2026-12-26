/**
 * WiFiManagerHTTP.cpp
 *
 * HTTP server setup, cacheable static assets, captive portal probes,
 * CSRF/auth protection, and HTML page handlers for WiFiManager.
 *
 * @license MIT
 */

#include "WiFiManager.h"

#if defined(ESP32)

void WiFiManager::setupHTTPServer() {
  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(F("Starting Web Portal"));
  #endif

  if (_httpPort != 80) {
    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(WM_DEBUG_VERBOSE, F("http server started with custom port: "), _httpPort);
    #endif
  }

  server.reset(new WM_WebServer(_httpPort));

  if (_webservercallback != NULL) {
    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(WM_DEBUG_VERBOSE, F("[CB] _webservercallback calling"));
    #endif
    _webservercallback();
  }

  // Cacheable static assets served directly from flash (.rodata / PROGMEM)
  server->on(WM_G(R_style),  HTTP_GET, std::bind(&WiFiManager::handleStyle, this));
  server->on(WM_G(R_script), HTTP_GET, std::bind(&WiFiManager::handleScript, this));
  server->on(WM_G(R_scanjson), HTTP_GET, std::bind(&WiFiManager::handleScanJson, this));

  // Portal routes
  server->on(WM_G(R_root),       std::bind(&WiFiManager::handleRoot, this));
  server->on(WM_G(R_wifi),       std::bind(&WiFiManager::handleWifi, this, true));
  server->on(WM_G(R_wifinoscan), std::bind(&WiFiManager::handleWifi, this, false));
  server->on(WM_G(R_wifisave),   std::bind(&WiFiManager::handleWifiSave, this));
  server->on(WM_G(R_info),       std::bind(&WiFiManager::handleInfo, this));
  server->on(WM_G(R_param),      std::bind(&WiFiManager::handleParam, this));
  server->on(WM_G(R_paramsave),  std::bind(&WiFiManager::handleParamSave, this));
  server->on(WM_G(R_restart),    std::bind(&WiFiManager::handleReset, this));
  server->on(WM_G(R_exit),       std::bind(&WiFiManager::handleExit, this));
  server->on(WM_G(R_close),      std::bind(&WiFiManager::handleClose, this));
  server->on(WM_G(R_erase),      std::bind(&WiFiManager::handleErase, this, false));
  server->on(WM_G(R_status),     std::bind(&WiFiManager::handleWiFiStatus, this));
  server->onNotFound(std::bind(&WiFiManager::handleNotFound, this));

  server->on(WM_G(R_update), std::bind(&WiFiManager::handleUpdate, this));
  server->on(WM_G(R_updatedone), HTTP_POST,
             std::bind(&WiFiManager::handleUpdateDone, this),
             std::bind(&WiFiManager::handleUpdating, this));

  // Common captive portal probe endpoints (unauthenticated so OS CNA triggers reliably).
  server->on("/generate_204", std::bind(&WiFiManager::handleProbe, this));
  server->on("/gen_204", std::bind(&WiFiManager::handleProbe, this));
  server->on("/hotspot-detect.html", std::bind(&WiFiManager::handleProbe, this));
  server->on("/library/test/success.html", std::bind(&WiFiManager::handleProbe, this));
  server->on("/ncsi.txt", std::bind(&WiFiManager::handleProbe, this));
  server->on("/connecttest.txt", std::bind(&WiFiManager::handleProbe, this));
  server->on("/redirect", std::bind(&WiFiManager::handleProbe, this));
  server->on("/connectivitycheck.gstatic.com/generate_204", std::bind(&WiFiManager::handleProbe, this));
  server->on("/canonical.html", std::bind(&WiFiManager::handleProbe, this));
  server->on("/success.txt", std::bind(&WiFiManager::handleProbe, this));
  server->on("/check_network_status.txt", std::bind(&WiFiManager::handleProbe, this));

  server->begin();
  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_VERBOSE, F("HTTP server started"));
  #endif
}

void WiFiManager::stopWebServer() {
  if (server) {
    server->stop();
    server.reset();
  }
}

void WiFiManager::handleStyle() {
  server->sendHeader(F("Cache-Control"), F("public, max-age=3600"));
#ifndef WM_CSS_CUSTOM
  server->send_P(200, HTTP_HEAD_CT_CSS, HTTP_STYLE_RAW);
#else
  server->send(200, FPSTR(HTTP_HEAD_CT_CSS), "");
#endif
}

void WiFiManager::handleScript() {
  server->sendHeader(F("Cache-Control"), F("public, max-age=3600"));
  server->send_P(200, HTTP_HEAD_CT_JS, HTTP_SCRIPT_RAW);
}

void WiFiManager::handleScanJson() {
  if (!handleRequest()) return;
  bool force = server->hasArg(F("refresh"));
  if (force || _lastscan == 0 || (millis() - _lastscan > _scancachetime)) {
    WiFi_scanNetworks(force, true);
  }
  int16_t scanState = WiFi.scanComplete();
  if (scanState == WIFI_SCAN_RUNNING) {
    server->sendHeader(F("Cache-Control"), F("no-store"));
    server->send(202, FPSTR(HTTP_HEAD_CT_JSON), F("{\"scanning\":true,\"networks\":[]}"));
    return;
  }
  if (scanState >= 0) {
    _numNetworks = scanState;
    _lastscan = millis();
  }

  String json;
  json.reserve(512);
  json += F("{\"scanning\":false,\"networks\":[");
  int n = _numNetworks;
  bool first = true;
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid == "") continue;
    int rssi = WiFi.RSSI(i);
    int quality = getRSSIasQuality(rssi);
    if (_minimumQuality != -1 && _minimumQuality >= quality) continue;
    if (!first) json += ',';
    first = false;
    // Escape JSON quotes and backslashes in SSID
    ssid.replace("\\", "\\\\");
    ssid.replace("\"", "\\\"");
    json += F("{\"ssid\":\"");
    json += ssid;
    json += F("\",\"rssi\":");
    json += String(rssi);
    json += F(",\"quality\":");
    json += String(quality);
    json += F(",\"auth\":\"");
    json += encryptionTypeStr(WiFi.encryptionType(i));
    json += F("\",\"open\":");
    json += (WiFi.encryptionType(i) == WM_WIFIOPEN) ? F("true") : F("false");
    json += '}';
  }
  json += F("]}");
  server->sendHeader(F("Cache-Control"), F("no-store"));
  server->send(200, FPSTR(HTTP_HEAD_CT_JSON), json);
}

String WiFiManager::getHTTPHead(String title, String classes) {
  String page;
  // Static CSS and JS are served from /style.css and /app.js with HTTP caching,
  // keeping per-request heap reservation small (~1 KB instead of ~9 KB).
  page.reserve(1024);
  page += FPSTR(HTTP_HEAD_START);
  page.replace(FPSTR(T_v), title);
  page += FPSTR(HTTP_ASSET_LINKS);
#ifdef WM_CSS_CUSTOM
  page += FPSTR(HTTP_STYLE);
#endif
  page += _customHeadElement;

  String p = FPSTR(HTTP_HEAD_END);
  if (_bodyClass != "") {
    if (classes != "") {
      classes += " ";
    }
    classes += _bodyClass;
  }
  p.replace(FPSTR(T_c), classes);
  page += p;

  if (_customBodyHeader) {
    page += _customBodyHeader;
  }

  return page;
}

String WiFiManager::getHTTPEnd() {
  String end = FPSTR(HTTP_END);
  if (_customBodyFooter) {
    end = String(_customBodyFooter) + end;
  }
  return end;
}

void WiFiManager::HTTPSend(const String &content) {
  server->sendHeader(F("Cache-Control"), F("no-cache, no-store, must-revalidate"));
  server->send(200, FPSTR(HTTP_HEAD_CT), content);
}

bool WiFiManager::handleRequest() {
  _webPortalAccessed = millis();

  if (_authEnabled) {
    if (!server->authenticate(_authUser.c_str(), _authPass.c_str())) {
      server->requestAuthentication(HTTPAuthMethod::BASIC_AUTH);
      DEBUG_WM(WM_DEBUG_DEV, F("AUTH FAIL"));
      return false;
    }
  }
  return true;
}

void WiFiManager::handleProbe() {
  String portal = String(F("http://")) + toStringIp(WiFi.softAPIP());
  if (_httpPort != 80) {
    portal += ":" + String(_httpPort);
  }
  portal += "/";
  server->sendHeader(F("Cache-Control"), F("no-cache, no-store, must-revalidate"));
  server->sendHeader(F("Pragma"), F("no-cache"));
  server->sendHeader(F("Expires"), F("-1"));
  server->sendHeader(F("Connection"), F("close"));
  server->sendHeader(F("Location"), portal, true);
  String body = F("<!doctype html><html><head><meta http-equiv=\"refresh\" content=\"0;url=");
  body += portal;
  body += F("\"></head><body>Redirecting to <a href=\"");
  body += portal;
  body += F("\">captive portal</a>...</body></html>");
  server->send(302, FPSTR(HTTP_HEAD_CT), body);
}

void WiFiManager::handleRoot() {
  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_VERBOSE, F("<- HTTP Root"));
  #endif
  if (captivePortal()) return;
  if (!handleRequest()) return;
  String page = getHTTPHead(_title, FPSTR(C_root));
  String str  = FPSTR(HTTP_ROOT_MAIN);
  str.replace(FPSTR(T_t), _title);
  str.replace(FPSTR(T_v), configPortalActive ? _apName : (getWiFiHostname() + " - " + WiFi.localIP().toString()));
  page += str;
  page += FPSTR(HTTP_PORTAL_OPTIONS);
  page += getMenuOut();
  reportStatus(page);
  page += getHTTPEnd();

  HTTPSend(page);
  if (_preloadwifiscan) WiFi_scanNetworks(_scancachetime, true);
}

void WiFiManager::handleWifi(boolean scan) {
  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_VERBOSE, F("<- HTTP Wifi"));
  #endif
  if (!handleRequest()) return;
  String page = getHTTPHead(FPSTR(S_titlewifi), FPSTR(C_wifi));
  page.reserve(3072);
  String hdr = FPSTR(HTTP_ROOT_MAIN);
  hdr.replace(FPSTR(T_t), FPSTR(S_titlewifi));
  hdr.replace(FPSTR(T_v), configPortalActive ? _apName : (getWiFiHostname() + " - " + WiFi.localIP().toString()));
  page += hdr;
  if (scan) {
    WiFi_scanNetworks(server->hasArg(F("refresh")), false);
    page += getScanItemOut();
  }
  String pitem = FPSTR(HTTP_FORM_START);
  pitem.replace(FPSTR(T_v), F("wifisave"));
  page += pitem;
  page += getCSRFInput();

  pitem = FPSTR(HTTP_FORM_WIFI);
  pitem.replace(FPSTR(T_v), htmlEntities(WiFi_SSID()));

  if (_showPassword) {
    pitem.replace(FPSTR(T_p), htmlEntities(WiFi_psk()));
  } else if (WiFi_psk() != "") {
    pitem.replace(FPSTR(T_p), FPSTR(S_passph));
  } else {
    pitem.replace(FPSTR(T_p), "");
  }

  page += pitem;
  page += getStaticOut();
  page += FPSTR(HTTP_FORM_WIFI_END);
  if (_paramsInWifi && _paramsCount > 0) {
    page += FPSTR(HTTP_FORM_PARAM_HEAD);
    page += getParamOut();
  }
  page += FPSTR(HTTP_FORM_END);
  page += FPSTR(HTTP_SCAN_LINK);
  if (_showBack) page += FPSTR(HTTP_BACKBTN);
  reportStatus(page);
  page += getHTTPEnd();

  HTTPSend(page);

  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_DEV, F("Sent config page"));
  #endif
}

void WiFiManager::handleParam() {
  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_VERBOSE, F("<- HTTP Param"));
  #endif
  if (!handleRequest()) return;
  String page = getHTTPHead(FPSTR(S_titleparam), FPSTR(C_param));
  String hdr = FPSTR(HTTP_ROOT_MAIN);
  hdr.replace(FPSTR(T_t), FPSTR(S_titleparam));
  hdr.replace(FPSTR(T_v), configPortalActive ? _apName : (getWiFiHostname() + " - " + WiFi.localIP().toString()));
  page += hdr;

  String pitem = FPSTR(HTTP_FORM_START);
  pitem.replace(FPSTR(T_v), F("paramsave"));
  page += pitem;
  page += getCSRFInput();

  page += getParamOut();
  page += FPSTR(HTTP_FORM_END);
  if (_showBack) page += FPSTR(HTTP_BACKBTN);
  reportStatus(page);
  page += getHTTPEnd();

  HTTPSend(page);

  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_DEV, F("Sent param page"));
  #endif
}

String WiFiManager::getMenuOut() {
  String page;

  for (size_t idx = 0; idx < _menuIds.size(); idx++) {
    uint8_t menuId = _menuIds[idx];
    String tok = (String)_menutokens[menuId];
    if (tok == "param" && _paramsCount == 0) continue;
    if (tok == "update" && !_otaEnabled) continue;
    if (tok == "sep") {
      // Omit separator if no visible menu item follows it (e.g., hidden "update" at end).
      bool hasNextVisible = false;
      for (size_t next = idx + 1; next < _menuIds.size(); next++) {
        String nextTok = (String)_menutokens[_menuIds[next]];
        if (nextTok == "param" && _paramsCount == 0) continue;
        if (nextTok == "update" && !_otaEnabled) continue;
        if (nextTok == "sep") continue;
        hasNextVisible = true;
        break;
      }
      if (!hasNextVisible) continue;
    }
    if (tok == "custom" && _customMenuHTML != NULL) {
      page += _customMenuHTML;
      continue;
    }
    String item = HTTP_PORTAL_MENU[menuId];
    if (item.indexOf("method='post'") > 0) {
      item.replace("<button", getCSRFInput() + "<button");
    }
    page += item;
    vTaskDelay(0);
  }

  return page;
}

String WiFiManager::getScanItemOut() {
  String page;
  page.reserve(2048);

  if (!_numNetworks) WiFi_scanNetworks();

  int n = _numNetworks;
  if (n == 0) {
    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(F("No networks found"));
    #endif
    page += FPSTR(S_nonetworks);
    page += F("<br/><br/>");
  } else {
    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(n, F("networks found"));
    #endif
    std::vector<int> indices(n);
    for (int i = 0; i < n; i++) {
      indices[i] = i;
    }

    // RSSI SORT
    for (int i = 0; i < n; i++) {
      for (int j = i + 1; j < n; j++) {
        if (WiFi.RSSI(indices[j]) > WiFi.RSSI(indices[i])) {
          std::swap(indices[i], indices[j]);
        }
      }
    }

    // Remove duplicates (must be RSSI sorted)
    if (_removeDuplicateAPs) {
      String cssid;
      for (int i = 0; i < n; i++) {
        if (indices[i] == -1) continue;
        cssid = WiFi.SSID(indices[i]);
        for (int j = i + 1; j < n; j++) {
          if (cssid == WiFi.SSID(indices[j])) {
            #ifdef WM_DEBUG_LEVEL
            DEBUG_WM(WM_DEBUG_VERBOSE, F("DUP AP:"), WiFi.SSID(indices[j]));
            #endif
            indices[j] = -1;
          }
        }
      }
    }

    String HTTP_ITEM_STR = FPSTR(HTTP_ITEM);
    HTTP_ITEM_STR.replace("{qp}", FPSTR(HTTP_ITEM_QP));
    HTTP_ITEM_STR.replace("{h}", _scanDispOptions ? "" : "h");
    HTTP_ITEM_STR.replace("{qi}", FPSTR(HTTP_ITEM_QI));
    HTTP_ITEM_STR.replace("{h}", _scanDispOptions ? "h" : "");

    bool tok_r = HTTP_ITEM_STR.indexOf(FPSTR(T_r)) > 0;
    bool tok_R = HTTP_ITEM_STR.indexOf(FPSTR(T_R)) > 0;
    bool tok_e = HTTP_ITEM_STR.indexOf(FPSTR(T_e)) > 0;
    bool tok_q = HTTP_ITEM_STR.indexOf(FPSTR(T_q)) > 0;
    bool tok_i = HTTP_ITEM_STR.indexOf(FPSTR(T_i)) > 0;

    for (int i = 0; i < n; i++) {
      if (indices[i] == -1) continue;

      #ifdef WM_DEBUG_LEVEL
      DEBUG_WM(WM_DEBUG_VERBOSE, F("AP: "), (String)WiFi.RSSI(indices[i]) + " " + (String)WiFi.SSID(indices[i]));
      #endif

      int rssiperc = getRSSIasQuality(WiFi.RSSI(indices[i]));
      uint8_t enc_type = WiFi.encryptionType(indices[i]);

      if (_minimumQuality == -1 || _minimumQuality < rssiperc) {
        String item = HTTP_ITEM_STR;
        if (WiFi.SSID(indices[i]) == "") {
          continue;
        }
        item.replace(FPSTR(T_V), htmlEntities(WiFi.SSID(indices[i])));
        item.replace(FPSTR(T_v), htmlEntities(WiFi.SSID(indices[i]), true));
        if (tok_e) item.replace(FPSTR(T_e), encryptionTypeStr(enc_type));
        if (tok_r) item.replace(FPSTR(T_r), (String)rssiperc);
        if (tok_R) item.replace(FPSTR(T_R), (String)WiFi.RSSI(indices[i]));
        if (tok_q) item.replace(FPSTR(T_q), (String)int(round(map(rssiperc, 0, 100, 1, 4))));
        if (tok_i) {
          if (enc_type != WM_WIFIOPEN) {
            item.replace(FPSTR(T_i), F("l"));
          } else {
            item.replace(FPSTR(T_i), "");
          }
        }
        #ifdef WM_DEBUG_LEVEL
        DEBUG_WM(WM_DEBUG_DEV, item);
        #endif
        page += item;
        vTaskDelay(0);
      } else {
        #ifdef WM_DEBUG_LEVEL
        DEBUG_WM(WM_DEBUG_VERBOSE, F("Skipping , does not meet _minimumQuality"));
        #endif
      }
    }
    page += FPSTR(HTTP_BR);
  }

  return page;
}

String WiFiManager::getIpForm(String id, String title, String value) {
  String item = FPSTR(HTTP_FORM_LABEL);
  item += FPSTR(HTTP_FORM_PARAM);
  item.replace(FPSTR(T_i), id);
  item.replace(FPSTR(T_n), id);
  item.replace(FPSTR(T_p), FPSTR(T_t));
  item.replace(FPSTR(T_t), title);
  item.replace(FPSTR(T_l), F("15"));
  item.replace(FPSTR(T_v), value);
  item.replace(FPSTR(T_c), "");
  return item;
}

String WiFiManager::getStaticOut() {
  String page;
  if ((_staShowStaticFields || _sta_static_ip) && _staShowStaticFields >= 0) {
    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(WM_DEBUG_DEV, F("_staShowStaticFields"));
    #endif
    page += FPSTR(HTTP_FORM_STATIC_HEAD);
    page += getIpForm(FPSTR(S_ip), FPSTR(S_staticip), (_sta_static_ip ? _sta_static_ip.toString() : ""));
    page += getIpForm(FPSTR(S_gw), FPSTR(S_staticgw), (_sta_static_gw ? _sta_static_gw.toString() : ""));
    page += getIpForm(FPSTR(S_sn), FPSTR(S_subnet), (_sta_static_sn ? _sta_static_sn.toString() : ""));
  }

  if ((_staShowDns || _sta_static_dns) && _staShowDns >= 0) {
    page += getIpForm(FPSTR(S_dns), FPSTR(S_staticdns), (_sta_static_dns ? _sta_static_dns.toString() : ""));
  }

  if (page != "") page += FPSTR(HTTP_BR);
  return page;
}

String WiFiManager::getParamOut() {
  String page;
  page.reserve(_paramsCount * 200);

  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_DEV, F("getParamOut"), _paramsCount);
  #endif

  if (_paramsCount > 0) {
    String HTTP_PARAM_temp = FPSTR(HTTP_FORM_LABEL);
    HTTP_PARAM_temp += FPSTR(HTTP_FORM_PARAM);
    bool tok_I = HTTP_PARAM_temp.indexOf(FPSTR(T_I)) > 0;
    bool tok_i = HTTP_PARAM_temp.indexOf(FPSTR(T_i)) > 0;
    bool tok_n = HTTP_PARAM_temp.indexOf(FPSTR(T_n)) > 0;
    bool tok_p = HTTP_PARAM_temp.indexOf(FPSTR(T_p)) > 0;
    bool tok_t = HTTP_PARAM_temp.indexOf(FPSTR(T_t)) > 0;
    bool tok_l = HTTP_PARAM_temp.indexOf(FPSTR(T_l)) > 0;
    bool tok_v = HTTP_PARAM_temp.indexOf(FPSTR(T_v)) > 0;
    bool tok_c = HTTP_PARAM_temp.indexOf(FPSTR(T_c)) > 0;

    char valLength[8];

    for (int i = 0; i < _paramsCount; i++) {
      if (_params[i] == NULL || _params[i]->_length > 99999) {
        #ifdef WM_DEBUG_LEVEL
        DEBUG_WM(WM_DEBUG_ERROR, F("[ERROR] WiFiManagerParameter is out of scope"));
        #endif
        return "";
      }
    }

    for (int i = 0; i < _paramsCount; i++) {
      String pitem;
      switch (_params[i]->getLabelPlacement()) {
        case WFM_LABEL_BEFORE:
          pitem = FPSTR(HTTP_FORM_LABEL);
          pitem += FPSTR(HTTP_FORM_PARAM);
          break;
        case WFM_LABEL_AFTER:
          pitem = FPSTR(HTTP_FORM_PARAM);
          pitem += FPSTR(HTTP_FORM_LABEL);
          break;
        default:
          pitem = FPSTR(HTTP_FORM_PARAM);
          break;
      }

      if (_params[i]->getID() != NULL) {
        if (tok_I) pitem.replace(FPSTR(T_I), (String)FPSTR(S_parampre) + (String)i);
        if (tok_i) pitem.replace(FPSTR(T_i), _params[i]->getID());
        if (tok_n) pitem.replace(FPSTR(T_n), _params[i]->getID());
        if (tok_p) pitem.replace(FPSTR(T_p), FPSTR(T_t));
        if (tok_t) pitem.replace(FPSTR(T_t), htmlEntities(_params[i]->getLabel()));
        snprintf(valLength, sizeof(valLength), "%d", _params[i]->getValueLength());
        if (tok_l) pitem.replace(FPSTR(T_l), valLength);
        if (tok_v) pitem.replace(FPSTR(T_v), htmlEntities(_params[i]->getValue()));
        if (tok_c) pitem.replace(FPSTR(T_c), _params[i]->getCustomHTML());
      } else {
        pitem = _params[i]->getCustomHTML();
      }

      page += pitem;
    }
  }

  return page;
}

void WiFiManager::handleWiFiStatus() {
  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_VERBOSE, F("<- HTTP WiFi status "));
  #endif
  if (!handleRequest()) return;
  String page;
  #ifdef WM_JSTEST
  page = FPSTR(HTTP_JS);
  #endif
  HTTPSend(page);
}

void WiFiManager::handleWifiSave() {
  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_VERBOSE, F("<- HTTP WiFi save "));
  DEBUG_WM(WM_DEBUG_DEV, F("Method:"), server->method() == HTTP_GET ? (String)FPSTR(S_GET) : (String)FPSTR(S_POST));
  #endif
  if (!handleRequest()) return;

  if (!validateCSRF()) {
    server->send(403, FPSTR(HTTP_HEAD_CT2), F("Invalid CSRF token"));
    return;
  }

  _ssid = server->arg(F("s"));
  _pass = server->arg(F("p"));

  if (_ssid == "" && _pass != "") {
    _ssid = WiFi_SSID(true);
    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(WM_DEBUG_VERBOSE, F("Detected WiFi password change"));
    #endif
  }

  #ifdef WM_DEBUG_LEVEL
  if (_debug && _debugLevel >= WM_DEBUG_MAX) {
    String requestinfo = "SERVER_REQUEST\n----------------\nURI: " + server->uri();
    requestinfo += "\nMethod: " + String((server->method() == HTTP_GET) ? "GET" : "POST");
    requestinfo += "\nArguments: " + String(server->args()) + "\n";
    for (uint8_t i = 0; i < server->args(); i++) {
      String argName = server->argName(i);
      String argValue = (argName == "p" || argName == "password") ? "***" : server->arg(i);
      requestinfo += " " + argName + ": " + argValue + "\n";
    }
    DEBUG_WM(WM_DEBUG_MAX, requestinfo);
  }
  #endif

  if (server->arg(FPSTR(S_ip)) != "") {
    String ip = server->arg(FPSTR(S_ip));
    optionalIPFromString(&_sta_static_ip, ip.c_str());
    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(WM_DEBUG_DEV, F("static ip:"), ip);
    #endif
  }
  if (server->arg(FPSTR(S_gw)) != "") {
    String gw = server->arg(FPSTR(S_gw));
    optionalIPFromString(&_sta_static_gw, gw.c_str());
    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(WM_DEBUG_DEV, F("static gateway:"), gw);
    #endif
  }
  if (server->arg(FPSTR(S_sn)) != "") {
    String sn = server->arg(FPSTR(S_sn));
    optionalIPFromString(&_sta_static_sn, sn.c_str());
    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(WM_DEBUG_DEV, F("static netmask:"), sn);
    #endif
  }
  if (server->arg(FPSTR(S_dns)) != "") {
    String dns = server->arg(FPSTR(S_dns));
    optionalIPFromString(&_sta_static_dns, dns.c_str());
    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(WM_DEBUG_DEV, F("static DNS:"), dns);
    #endif
  }

  if (_presavewificallback != NULL) {
    _presavewificallback();
  }

  if (_paramsInWifi) doParamSave();

  String page;
  if (_ssid == "") {
    page = getHTTPHead(FPSTR(S_titlewifisettings), FPSTR(C_wifi));
    page += FPSTR(HTTP_PARAMSAVED);
  } else {
    page = getHTTPHead(FPSTR(S_titlewifisaved), FPSTR(C_wifi));
    page += FPSTR(HTTP_SAVED);
  }

  if (_showBack) page += FPSTR(HTTP_BACKBTN);
  page += getHTTPEnd();

  server->sendHeader(FPSTR(HTTP_HEAD_CORS), FPSTR(HTTP_HEAD_CORS_ALLOW_ALL));
  HTTPSend(page);

  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_DEV, F("Sent wifi save page"));
  #endif

  // Schedule STA connection without blocking the HTTP handler or caller loop.
  uint64_t delayUs = _enableCaptivePortal ? (static_cast<uint64_t>(_cpclosedelay) * 1000ULL) : 0ULL;
  _connectAtUs = esp_timer_get_time() + delayUs;
  _pendingConnect = true;
  connect = true;
}

void WiFiManager::handleParamSave() {
  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_VERBOSE, F("<- HTTP Param save "));
  DEBUG_WM(WM_DEBUG_DEV, F("Method:"), server->method() == HTTP_GET ? (String)FPSTR(S_GET) : (String)FPSTR(S_POST));
  #endif
  if (!handleRequest()) return;

  if (!validateCSRF()) {
    server->send(403, FPSTR(HTTP_HEAD_CT2), F("Invalid CSRF token"));
    return;
  }

  doParamSave();

  String page = getHTTPHead(FPSTR(S_titleparamsaved), FPSTR(C_param));
  page += FPSTR(HTTP_PARAMSAVED);
  if (_showBack) page += FPSTR(HTTP_BACKBTN);
  page += getHTTPEnd();

  HTTPSend(page);

  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_DEV, F("Sent param save page"));
  #endif
}

void WiFiManager::doParamSave() {
  if (_presaveparamscallback != NULL) {
    _presaveparamscallback();
  }

  if (_paramsCount > 0) {
    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(WM_DEBUG_VERBOSE, F("Parameters"));
    DEBUG_WM(WM_DEBUG_VERBOSE, FPSTR(D_HR));
    #endif

    for (int i = 0; i < _paramsCount; i++) {
      if (_params[i] == NULL || _params[i]->_length > 99999) {
        #ifdef WM_DEBUG_LEVEL
        DEBUG_WM(WM_DEBUG_ERROR, F("[ERROR] WiFiManagerParameter is out of scope"));
        #endif
        break;
      }
      String name = (String)FPSTR(S_parampre) + (String)i;
      String value;
      if (server->hasArg(name)) {
        value = server->arg(name);
      } else {
        value = server->arg(_params[i]->getID());
      }

      value.toCharArray(_params[i]->_value, _params[i]->_length + 1);
      if (_storageReady) {
        _storage.saveParam(_params[i]->getID(), value);
      }
      #ifdef WM_DEBUG_LEVEL
      DEBUG_WM(WM_DEBUG_VERBOSE, (String)_params[i]->getID() + ":", value);
      #endif
    }
    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(WM_DEBUG_VERBOSE, FPSTR(D_HR));
    #endif
  }

  if (_saveparamscallback != NULL) {
    _saveparamscallback();
  }
}

void WiFiManager::handleInfo() {
  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_VERBOSE, F("<- HTTP Info"));
  #endif
  if (!handleRequest()) return;
  String page = getHTTPHead(FPSTR(S_titleinfo), FPSTR(C_info));
  page.reserve(4096);
  String hdr = FPSTR(HTTP_ROOT_MAIN);
  hdr.replace(FPSTR(T_t), FPSTR(S_titleinfo));
  hdr.replace(FPSTR(T_v), configPortalActive ? _apName : (getWiFiHostname() + " - " + WiFi.localIP().toString()));
  page += hdr;
  reportStatus(page);

  static const char * const infoids[] = {
    "esphead", "uptime", "chipid", "chiprev", "idesize", "flashsize",
    "cpufreq", "freeheap", "memsketch", "memsmeter", "lastreset", "temp",
    "wifihead", "conx", "stassid", "staip", "stagw", "stasub", "dnss",
    "host", "stamac", "apssid", "wifiaphead", "apip", "apmac", "aphost", "apbssid"
  };

  for (size_t i = 0; i < sizeof(infoids) / sizeof(infoids[0]); i++) {
    page += getInfoData(infoids[i]);
  }
  page += F("</dl>");

  page += F("<h3>About</h3><hr><dl>");
  page += getInfoData("aboutver");
  page += getInfoData("aboutarduinover");
  page += getInfoData("aboutidfver");
  page += getInfoData("aboutdate");
  page += F("</dl>");

  if (_showInfoUpdate && _otaEnabled) {
    page += FPSTR(HTTP_UPDATEBTN);
  }
  if (_showInfoErase) {
    String eraseBtn = FPSTR(HTTP_ERASEBTN);
    eraseBtn.replace("<button", getCSRFInput() + "<button");
    page += eraseBtn;
  }
  if (_showBack) page += FPSTR(HTTP_BACKBTN);
  page += FPSTR(HTTP_HELP);
  page += getHTTPEnd();

  HTTPSend(page);

  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_DEV, F("Sent info page"));
  #endif
}

String WiFiManager::getInfoData(String id) {
  String p;
  if (id == F("esphead")) {
    p = FPSTR(HTTP_INFO_esphead);
    p.replace(FPSTR(T_1), (String)ESP.getChipModel());
  } else if (id == F("wifihead")) {
    p = FPSTR(HTTP_INFO_wifihead);
    p.replace(FPSTR(T_1), getModeString(WiFi.getMode()));
  } else if (id == F("uptime")) {
    uint64_t upSec = static_cast<uint64_t>(esp_timer_get_time()) / 1000000ULL;
    p = FPSTR(HTTP_INFO_uptime);
    p.replace(FPSTR(T_1), String(static_cast<unsigned long>(upSec / 60ULL)));
    p.replace(FPSTR(T_2), String(static_cast<unsigned long>(upSec % 60ULL)));
  } else if (id == F("chipid")) {
    p = FPSTR(HTTP_INFO_chipid);
    p.replace(FPSTR(T_1), String(WIFI_getChipId(), HEX));
  } else if (id == F("chiprev")) {
    p = FPSTR(HTTP_INFO_chiprev);
    p.replace(FPSTR(T_1), String(ESP.getChipRevision()));
  } else if (id == F("idesize")) {
    p = FPSTR(HTTP_INFO_idesize);
    p.replace(FPSTR(T_1), String(ESP.getFlashChipSize()));
  } else if (id == F("flashsize")) {
    p = FPSTR(HTTP_INFO_psrsize);
    p.replace(FPSTR(T_1), String(ESP.getPsramSize()));
  } else if (id == F("cpufreq")) {
    p = FPSTR(HTTP_INFO_cpufreq);
    p.replace(FPSTR(T_1), String(ESP.getCpuFreqMHz()));
  } else if (id == F("freeheap")) {
    p = FPSTR(HTTP_INFO_freeheap);
    p.replace(FPSTR(T_1), String(ESP.getFreeHeap()));
  } else if (id == F("memsketch")) {
    p = FPSTR(HTTP_INFO_memsketch);
    p.replace(FPSTR(T_1), String(ESP.getSketchSize()));
    p.replace(FPSTR(T_2), String(ESP.getSketchSize() + ESP.getFreeSketchSpace()));
  } else if (id == F("memsmeter")) {
    p = FPSTR(HTTP_INFO_memsmeter);
    p.replace(FPSTR(T_1), String(ESP.getSketchSize()));
    p.replace(FPSTR(T_2), String(ESP.getSketchSize() + ESP.getFreeSketchSpace()));
  } else if (id == F("lastreset")) {
    p = FPSTR(HTTP_INFO_lastreset);
    const char *reasonStr = "Unknown";
    switch (esp_reset_reason()) {
      case ESP_RST_POWERON:   reasonStr = "Power-on"; break;
      case ESP_RST_EXT:       reasonStr = "External pin"; break;
      case ESP_RST_SW:        reasonStr = "Software reset"; break;
      case ESP_RST_PANIC:     reasonStr = "Exception / panic"; break;
      case ESP_RST_INT_WDT:   reasonStr = "Interrupt watchdog"; break;
      case ESP_RST_TASK_WDT:  reasonStr = "Task watchdog"; break;
      case ESP_RST_WDT:       reasonStr = "Other watchdog"; break;
      case ESP_RST_DEEPSLEEP: reasonStr = "Deep sleep wake"; break;
      case ESP_RST_BROWNOUT:  reasonStr = "Brownout"; break;
      case ESP_RST_SDIO:      reasonStr = "SDIO"; break;
      default:                reasonStr = "Unknown"; break;
    }
    p.replace(FPSTR(T_1), reasonStr);
  } else if (id == F("apip")) {
    p = FPSTR(HTTP_INFO_apip);
    p.replace(FPSTR(T_1), WiFi.softAPIP().toString());
  } else if (id == F("apmac")) {
    p = FPSTR(HTTP_INFO_apmac);
    p.replace(FPSTR(T_1), (String)WiFi.softAPmacAddress());
  } else if (id == F("aphost")) {
    p = FPSTR(HTTP_INFO_aphost);
    p.replace(FPSTR(T_1), WiFi.softAPgetHostname());
  } else if (id == F("apssid")) {
    p = FPSTR(HTTP_INFO_apssid);
    wifi_config_t conf;
    esp_wifi_get_config(WIFI_IF_AP, &conf);
    p.replace(FPSTR(T_1), htmlEntities(String(reinterpret_cast<char*>(conf.ap.ssid))));
  } else if (id == F("apbssid")) {
    p = FPSTR(HTTP_INFO_apbssid);
    p.replace(FPSTR(T_1), (String)WiFi.BSSIDstr());
  } else if (id == F("stassid")) {
    p = FPSTR(HTTP_INFO_stassid);
    p.replace(FPSTR(T_1), htmlEntities((String)WiFi_SSID()));
  } else if (id == F("staip")) {
    p = FPSTR(HTTP_INFO_staip);
    p.replace(FPSTR(T_1), WiFi.localIP().toString());
  } else if (id == F("stagw")) {
    p = FPSTR(HTTP_INFO_stagw);
    p.replace(FPSTR(T_1), WiFi.gatewayIP().toString());
  } else if (id == F("stasub")) {
    p = FPSTR(HTTP_INFO_stasub);
    p.replace(FPSTR(T_1), WiFi.subnetMask().toString());
  } else if (id == F("dnss")) {
    p = FPSTR(HTTP_INFO_dnss);
    p.replace(FPSTR(T_1), WiFi.dnsIP().toString());
  } else if (id == F("host")) {
    p = FPSTR(HTTP_INFO_host);
    p.replace(FPSTR(T_1), WiFi.getHostname());
  } else if (id == F("stamac")) {
    p = FPSTR(HTTP_INFO_stamac);
    p.replace(FPSTR(T_1), WiFi.macAddress());
  } else if (id == F("conx")) {
    p = FPSTR(HTTP_INFO_conx);
    p.replace(FPSTR(T_1), WiFi.isConnected() ? FPSTR(S_y) : FPSTR(S_n));
  }
  #if !defined(WM_NOTEMP)
  else if (id == F("temp")) {
    float tc = temperatureRead();
    p = FPSTR(HTTP_INFO_temp);
    p.replace(FPSTR(T_1), String(tc, 1));
    p.replace(FPSTR(T_2), String(tc * 1.8f + 32.0f, 1));
  }
  #endif
  else if (id == F("aboutver")) {
    p = FPSTR(HTTP_INFO_aboutver);
    p.replace(FPSTR(T_1), FPSTR(WM_VERSION_STR));
  } else if (id == F("aboutarduinover")) {
    #ifdef VER_ARDUINO_STR
    p = FPSTR(HTTP_INFO_aboutarduino);
    p.replace(FPSTR(T_1), String(VER_ARDUINO_STR));
    #endif
  } else if (id == F("aboutidfver") || id == F("aboutsdkver")) {
    p = FPSTR(HTTP_INFO_aboutsdk);
    p.replace(FPSTR(T_1), (String)esp_get_idf_version());
  } else if (id == F("aboutdate")) {
    p = FPSTR(HTTP_INFO_aboutdate);
    p.replace(FPSTR(T_1), String(__DATE__ " " __TIME__));
  }
  return p;
}

void WiFiManager::handleExit() {
  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_VERBOSE, F("<- HTTP Exit"));
  #endif
  if (!handleRequest()) return;
  String page = getHTTPHead(FPSTR(S_titleexit), FPSTR(C_exit));
  page += FPSTR(S_exiting);
  page += getHTTPEnd();
  HTTPSend(page);
  _pendingAbort = true;
  _abortAtUs = esp_timer_get_time() + 1500000ULL;
}

void WiFiManager::handleReset() {
  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_VERBOSE, F("<- HTTP Reset"));
  #endif
  if (!handleRequest()) return;
  String page = getHTTPHead(FPSTR(S_titlereset), FPSTR(C_restart));
  page += FPSTR(S_resetting);
  page += getHTTPEnd();
  HTTPSend(page);

  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(F("RESETTING ESP"));
  #endif
  _pendingReboot = true;
  _rebootAtUs = esp_timer_get_time() + 1000000ULL;
}

void WiFiManager::handleErase(boolean opt) {
  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_NOTIFY, F("<- HTTP Erase"));
  #endif
  if (!handleRequest()) return;
  if (server->method() != HTTP_POST || !validateCSRF()) {
    server->send(403, FPSTR(HTTP_HEAD_CT2), F("Invalid request or CSRF token"));
    return;
  }
  String page = getHTTPHead(FPSTR(S_titleerase), FPSTR(C_erase));

  bool ret = erase(opt);
  if (_storageReady) {
    ret = _storage.clearAll() && ret;
  }

  if (ret) {
    page += FPSTR(S_resetting);
  } else {
    page += FPSTR(S_error);
    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(WM_DEBUG_ERROR, F("[ERROR] WiFi EraseConfig failed"));
    #endif
  }

  page += getHTTPEnd();
  HTTPSend(page);

  if (ret) {
    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(F("RESETTING ESP"));
    #endif
    _pendingReboot = true;
    _rebootAtUs = esp_timer_get_time() + 1500000ULL;
  }
}

void WiFiManager::handleNotFound() {
  if (captivePortal()) return;
  if (!handleRequest()) return;
  String message = FPSTR(S_notfound);

  server->sendHeader(F("Cache-Control"), F("no-cache, no-store, must-revalidate"));
  server->sendHeader(F("Pragma"), F("no-cache"));
  server->sendHeader(F("Expires"), F("-1"));
  server->send(404, FPSTR(HTTP_HEAD_CT2), message);
}

boolean WiFiManager::captivePortal() {
  if (!_enableCaptivePortal || !configPortalActive) return false;

  String serverLoc = toStringIp(server->client().localIP());

  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_DEV, "-> " + server->hostHeader());
  DEBUG_WM(WM_DEBUG_DEV, "serverLoc " + serverLoc);
  #endif

  if (serverLoc == "0.0.0.0") {
    if (WiFi.status() != WL_CONNECTED)
      serverLoc = toStringIp(WiFi.softAPIP());
    else
      serverLoc = toStringIp(WiFi.localIP());
  }

  if (_httpPort != 80) serverLoc += ":" + (String)_httpPort;
  bool doredirect = serverLoc != server->hostHeader();

  if (doredirect) {
    #ifdef WM_DEBUG_LEVEL
    DEBUG_WM(WM_DEBUG_VERBOSE, F("<- Request redirected to captive portal"));
    DEBUG_WM(WM_DEBUG_DEV, "serverLoc " + serverLoc);
    #endif
    String portal = String(F("http://")) + serverLoc + "/";
    server->sendHeader(F("Cache-Control"), F("no-cache, no-store, must-revalidate"));
    server->sendHeader(F("Pragma"), F("no-cache"));
    server->sendHeader(F("Expires"), F("-1"));
    server->sendHeader(F("Connection"), F("close"));
    server->sendHeader(F("Location"), portal, true);
    String body = F("<!doctype html><html><head><meta http-equiv=\"refresh\" content=\"0;url=");
    body += portal;
    body += F("\"></head><body>Redirecting to <a href=\"");
    body += portal;
    body += F("\">captive portal</a>...</body></html>");
    server->send(302, FPSTR(HTTP_HEAD_CT), body);
    return true;
  }
  return false;
}

void WiFiManager::stopCaptivePortal() {
  _enableCaptivePortal = false;
}

void WiFiManager::handleClose() {
  DEBUG_WM(WM_DEBUG_VERBOSE, F("Disabling Captive Portal"));
  stopCaptivePortal();
  #ifdef WM_DEBUG_LEVEL
  DEBUG_WM(WM_DEBUG_VERBOSE, F("<- HTTP close"));
  #endif
  if (!handleRequest()) return;
  String page = getHTTPHead(FPSTR(S_titleclose), FPSTR(C_close));
  page += FPSTR(S_closing);
  page += getHTTPEnd();
  HTTPSend(page);
}

void WiFiManager::reportStatus(String &page) {
  DEBUG_WM(WM_DEBUG_DEV, F("[WIFI] reportStatus prev:"), getWLStatusString(_lastconxresult));
  DEBUG_WM(WM_DEBUG_DEV, F("[WIFI] reportStatus current:"), getWLStatusString(WiFi.status()));
  String str;
  if (WiFi_SSID() != "") {
    if (WiFi.status() == WL_CONNECTED) {
      str = FPSTR(HTTP_STATUS_ON);
      str.replace(FPSTR(T_i), WiFi.localIP().toString());
      str.replace(FPSTR(T_v), htmlEntities(WiFi_SSID()));
    } else {
      str = FPSTR(HTTP_STATUS_OFF);
      str.replace(FPSTR(T_v), htmlEntities(WiFi_SSID()));
      if (_lastconxresult == WL_STATION_WRONG_PASSWORD) {
        str.replace(FPSTR(T_c), "D");
        str.replace(FPSTR(T_r), FPSTR(HTTP_STATUS_OFFPW));
      } else if (_lastconxresult == WL_NO_SSID_AVAIL) {
        str.replace(FPSTR(T_c), "D");
        str.replace(FPSTR(T_r), FPSTR(HTTP_STATUS_OFFNOAP));
      } else if (_lastconxresult == WL_CONNECT_FAILED) {
        str.replace(FPSTR(T_c), "D");
        str.replace(FPSTR(T_r), FPSTR(HTTP_STATUS_OFFFAIL));
      } else if (_lastconxresult == WL_CONNECTION_LOST) {
        str.replace(FPSTR(T_c), "D");
        str.replace(FPSTR(T_r), FPSTR(HTTP_STATUS_OFFFAIL));
      } else {
        str.replace(FPSTR(T_c), "");
        str.replace(FPSTR(T_r), "");
      }
    }
  } else {
    str = FPSTR(HTTP_STATUS_NONE);
  }
  page += str;
}

String WiFiManager::getCSRFInput() {
  if (_csrfToken == "") return "";
  return "<input type='hidden' name='csrf' value='" + _csrfToken + "'>";
}

bool WiFiManager::constantTimeEquals(const String &a, const String &b) {
  if (a.length() != b.length()) {
    return false;
  }
  uint8_t diff = 0;
  for (size_t i = 0; i < a.length(); i++) {
    diff |= static_cast<uint8_t>(a[i]) ^ static_cast<uint8_t>(b[i]);
  }
  return diff == 0;
}

bool WiFiManager::validateCSRF() {
  if (_csrfToken == "") return true;
  return constantTimeEquals(server->arg(F("csrf")), _csrfToken);
}

void WiFiManager::generateCSRFToken() {
  // Use ESP32 hardware TRNG (128-bit entropy) instead of unseeded PRNG.
  uint8_t raw[16];
  esp_fill_random(raw, sizeof(raw));
  char buf[33];
  for (size_t i = 0; i < sizeof(raw); i++) {
    snprintf(buf + (i * 2), 3, "%02x", raw[i]);
  }
  buf[32] = '\0';
  _csrfToken = String(buf);
}

#endif

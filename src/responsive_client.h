#pragma once

#include <ESP8266WiFi.h>
#include <WiFiClient.h>
#include <memory>

#include "web.h"

// WiFiClient that opportunistically services web requests while waiting for
// upstream data, and uses a short DNS/TCP connect timeout so a dead upstream
// cannot freeze the configuration UI.
class ResponsiveWiFiClient : public WiFiClient {
 public:
  ResponsiveWiFiClient() : WiFiClient() {}
  ResponsiveWiFiClient(const ResponsiveWiFiClient& other) : WiFiClient(other) {}

  std::unique_ptr<WiFiClient> clone() const override {
    return std::unique_ptr<WiFiClient>(new ResponsiveWiFiClient(*this));
  }

  int connect(const char* host, uint16_t port) override {
    unsigned long saved = _timeout;
    _timeout = 1500;
    int r = WiFiClient::connect(host, port);
    _timeout = saved;
    return r;
  }

  int connect(IPAddress ip, uint16_t port) override {
    unsigned long saved = _timeout;
    _timeout = 1500;
    int r = WiFiClient::connect(ip, port);
    _timeout = saved;
    return r;
  }

  int available() override {
    int n = WiFiClient::available();
    if (!n) {
      static uint32_t last = 0;
      uint32_t now = millis();
      if (now - last >= 5) {
        last = now;
        web_loop();
      }
    }
    return n;
  }
};

#include <WiFi.h>
#include <HTTPClient.h>
#include "config.h"

// Shelly Dimmer 2 (Gen1). Each command supports a 0..5000 ms transition.
constexpr uint32_t STEP_MS = 5000;
constexpr uint32_t RETRY_MS = 3000;
constexpr int DOWN_STEPS = 12;
constexpr int UP_STEPS = 8;
static_assert(MIN_BRIGHTNESS >= 1 && MIN_BRIGHTNESS < 100, "Invalid minimum brightness");

String selectedSSID;
uint32_t due = 0;
int phase = -1; // -1: initialize at 100%; 0..19: cycle steps
bool connecting = false;
uint32_t connectStarted = 0;

bool elapsed(uint32_t when) { return (int32_t)(millis() - when) >= 0; }

String findShelly() {
  if (strlen(SHELLY_SSID)) return String(SHELLY_SSID);
  int count = WiFi.scanNetworks();
  String found;
  int matches = 0;
  for (int i = 0; i < count; ++i) {
    String ssid = WiFi.SSID(i);
    String lower = ssid;
    lower.toLowerCase();
    if (lower.startsWith("shellydimmer")) {
      found = ssid;
      ++matches;
      Serial.println("Shelly encontrado: " + ssid);
    }
  }
  WiFi.scanDelete();
  if (matches != 1) {
    Serial.println("Se necesita exactamente un Shelly visible; indica su SSID en config.h si hay varios o ninguno.");
    return "";
  }
  return found;
}

bool sendBrightness(int brightness, uint32_t transition, bool turnOn) {
  WiFiClient client;
  HTTPClient http;
  String url = String("http://") + SHELLY_IP + "/light/0?brightness=" + brightness + "&transition=" + transition;
  if (turnOn) url += "&turn=on";
  if (!http.begin(client, url)) return false;
  http.setConnectTimeout(1500);
  http.setTimeout(1500);
  if (strlen(SHELLY_HTTP_USER)) http.setAuthorization(SHELLY_HTTP_USER, SHELLY_HTTP_PASSWORD);
  int code = http.GET();
  http.end();
  Serial.printf("Brillo %d%% | transicion %lu ms | HTTP %d\n", brightness, (unsigned long)transition, code);
  return code == 200;
}

int targetForStep(int step) {
  const int range = 100 - MIN_BRIGHTNESS;
  if (step < DOWN_STEPS) {
    return 100 - (range * (step + 1) + DOWN_STEPS / 2) / DOWN_STEPS;
  }
  const int n = step - DOWN_STEPS + 1;
  return MIN_BRIGHTNESS + (range * n + UP_STEPS / 2) / UP_STEPS;
}

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);
  WiFi.setSleep(false);
  Serial.println("Atenuador de luz pesebre | ESP32 + Shelly Dimmer 2");
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    phase = -1;
    if (connecting) {
      if (millis() - connectStarted >= 15000) {
        WiFi.disconnect();
        connecting = false;
        selectedSSID = "";
        due = millis() + RETRY_MS;
      }
    } else if (elapsed(due)) {
      selectedSSID = findShelly();
      if (selectedSSID.length()) {
        Serial.println("Conectando a " + selectedSSID);
        WiFi.begin(selectedSSID.c_str(), SHELLY_WIFI_PASSWORD);
        connectStarted = millis();
        connecting = true;
      } else {
        due = millis() + RETRY_MS;
      }
    }
    delay(50);
    return;
  }
  if (connecting) {
    connecting = false;
    due = millis();
    Serial.print("WiFi conectado. IP ESP32: ");
    Serial.println(WiFi.localIP());
  }
  if (!elapsed(due)) { delay(10); return; }
  uint32_t started = millis();
  if (phase == -1) {
    if (sendBrightness(100, 1000, true)) {
      phase = 0;
      due = started + 1000;
    } else {
      due = millis() + RETRY_MS;
    }
    return;
  }
  if (sendBrightness(targetForStep(phase), STEP_MS, false)) {
    phase = (phase + 1) % (DOWN_STEPS + UP_STEPS);
    due = started + STEP_MS;
  } else {
    // Do not accelerate or skip steps after communication failure.
    // Restart at 100% once the device responds again.
    phase = -1;
    due = millis() + RETRY_MS;
  }
}

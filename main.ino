// NodeMCU V3 (ESP8266) + AHT20 -> ThingSpeak
// Wiring: SDA = D2, SCL = D1, and D0 -> RST (needed to wake from sleep)
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <Wire.h>
#include <WiFiManager.h>       // Library: "WiFiManager" by tzapu
#include <Adafruit_AHTX0.h>    // Library: "Adafruit AHTX0"

// --- CONFIGURATION ---
const char* API_KEY    = "TIKDEVKCTBBKQSX4";   // ThingSpeak Write API key
const char* SETUP_AP   = "room-data";          // Hotspot name for Wi-Fi setup
const char* SETUP_PASS = "sensor123";          // Hotspot password (min 8 chars)

const uint32_t SEND_EVERY_SEC     = 60;
const uint32_t WIFI_TIMEOUT_MS    = 10000;
const uint16_t PORTAL_TIMEOUT_SEC = 180;
const int      FLASH_BUTTON       = 0;         // FLASH button (GPIO0)

void printConnection() {
  Serial.printf("[WiFi] Connected to '%s'\n", WiFi.SSID().c_str());
  Serial.print("[WiFi] IP address: ");
  Serial.println(WiFi.localIP());
  Serial.printf("[WiFi] Signal: %d dBm\n", WiFi.RSSI());
}

// Runs when the setup hotspot opens
void onPortalStart(WiFiManager* wm) {
  Serial.println();
  Serial.println("[Setup] *** HOTSPOT IS ON ***");
  Serial.printf("[Setup] Network : %s\n", SETUP_AP);
  Serial.printf("[Setup] Password: %s\n", SETUP_PASS);
  Serial.print("[Setup] Page    : http://");
  Serial.println(WiFi.softAPIP());
  Serial.printf("[Setup] Closes after %u seconds\n", PORTAL_TIMEOUT_SEC);
}

// The setup hotspot only opens after power-on or a normal reset
bool connectWiFi(bool freshBoot) {
  WiFi.mode(WIFI_STA);
  String saved = WiFi.SSID();
  Serial.printf("[WiFi] Saved network: %s\n", saved.length() ? saved.c_str() : "(none)");

  if (freshBoot) {
    pinMode(FLASH_BUTTON, INPUT_PULLUP);
    Serial.println("[Setup] Press FLASH now to open the hotspot");

    bool forceSetup = false;
    for (int sec = 5; sec > 0 && !forceSetup; sec--) {
      Serial.printf("[Setup] %d...\n", sec);
      for (int i = 0; i < 20 && !forceSetup; i++) {
        delay(50);
        forceSetup = (digitalRead(FLASH_BUTTON) == LOW);
      }
    }

    WiFiManager wm;
    wm.setDebugOutput(true);
    wm.setAPCallback(onPortalStart);
    wm.setConnectTimeout(15);
    wm.setConfigPortalTimeout(PORTAL_TIMEOUT_SEC);

    bool ok;
    if (forceSetup) {
      Serial.println("[Setup] FLASH pressed, opening hotspot");
      ok = wm.startConfigPortal(SETUP_AP, SETUP_PASS);
    } else {
      Serial.println("[Setup] Trying saved network, hotspot opens only if this fails");
      ok = wm.autoConnect(SETUP_AP, SETUP_PASS);
    }

    if (ok) printConnection();
    else    Serial.println("[Setup] Not connected (hotspot timed out)");
    return ok;
  }

  // Normal wake-up: use saved Wi-Fi, never open the hotspot (saves power)
  Serial.print("[WiFi] Connecting");
  WiFi.begin();
  uint32_t start = millis();
  uint32_t lastDot = start;
  while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_TIMEOUT_MS) {
    delay(50);
    if (millis() - lastDot >= 500) {
      lastDot = millis();
      Serial.print(".");
    }
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    printConnection();
    return true;
  }
  Serial.printf("[WiFi] Failed (status %d). Unplug and replug to set up Wi-Fi\n", WiFi.status());
  return false;
}

// Returns true if ThingSpeak accepted the reading
bool uploadData(float temp, float hum) {
  WiFiClient client;
  HTTPClient http;
  String url = String("http://api.thingspeak.com/update?api_key=") + API_KEY +
               "&field1=" + String(temp, 1) +
               "&field2=" + String(hum, 1);

  Serial.printf("[Upload] Temperature: %.1f C, Humidity: %.1f %%\n", temp, hum);
  Serial.println("[Upload] Sending to ThingSpeak...");
  http.setTimeout(5000);
  if (!http.begin(client, url)) {
    Serial.println("[Upload] Could not start the request");
    return false;
  }

  bool sent = false;
  int code = http.GET();
  if (code > 0) {
    String reply = http.getString();
    Serial.printf("[Upload] HTTP %d, reply: %s\n", code, reply.c_str());
    if (code == 200 && reply.toInt() > 0) {
      Serial.println("[Upload] Success");
      sent = true;
    } else {
      Serial.println("[Upload] Rejected: check the API key, or it was sent too soon");
    }
  } else {
    Serial.printf("[Upload] Failed: %s\n", http.errorToString(code).c_str());
  }
  http.end();
  return sent;
}

void goToSleep() {
  // Subtract the time spent awake so uploads stay about 60 s apart
  uint64_t periodUs = SEND_EVERY_SEC * 1000000ULL;
  uint64_t awakeUs  = (uint64_t)millis() * 1000ULL;
  uint64_t sleepUs  = (awakeUs + 5000000ULL < periodUs) ? periodUs - awakeUs : periodUs;

  Serial.printf("[Sleep] Awake for %lu ms, sleeping %lu s\n",
                millis(), (unsigned long)(sleepUs / 1000000ULL));
  Serial.println("[Sleep] (D0 must be wired to RST to wake up)");
  Serial.flush();

  // No WiFi.disconnect() here: on ESP8266 it can erase the saved Wi-Fi
  ESP.deepSleep(sleepUs);
}

void setup() {
  Serial.begin(115200);
  delay(200);

  Serial.println();
  Serial.println("===== Room sensor =====");
  Serial.printf("[Boot] Reset reason: %s\n", ESP.getResetReason().c_str());

  bool freshBoot = ESP.getResetInfoPtr()->reason != REASON_DEEP_SLEEP_AWAKE;

  // Read before Wi-Fi starts, so radio heat doesn't skew the temperature
  Adafruit_AHTX0 aht;
  sensors_event_t hum, temp;
  Wire.begin();                    // SDA = D2, SCL = D1
  bool sensorOk = aht.begin() && aht.getEvent(&hum, &temp);

  if (sensorOk) {
    Serial.printf("[Sensor] Temperature: %.1f C\n", temp.temperature);
    Serial.printf("[Sensor] Humidity   : %.1f %%\n", hum.relative_humidity);
  } else {
    Serial.println("[Sensor] AHT20 not found, check VIN, GND, SDA=D2, SCL=D1");
  }

  // On timer wake-ups, skip Wi-Fi entirely if there is nothing to send
  if (freshBoot || sensorOk) {
    bool online = connectWiFi(freshBoot);
    if (online && sensorOk) {
      bool sent = uploadData(temp.temperature, hum.relative_humidity);

      // Make sure the first reading after boot gets through
      for (int retry = 1; freshBoot && !sent && retry <= 2; retry++) {
        Serial.printf("[Upload] Retry %d of 2 in 16 seconds\n", retry);
        delay(16000);          // ThingSpeak allows one update every 15 s
        sent = uploadData(temp.temperature, hum.relative_humidity);
      }
    }
  }

  goToSleep();
}

void loop() {
  // Never reached: the board sleeps at the end of setup()
}
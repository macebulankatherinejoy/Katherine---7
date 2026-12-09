
#define ENABLE_USER_AUTH
#define ENABLE_DATABASE

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <FirebaseClient.h>
#include <DHT.h>
#include <LittleFS.h>
#include <WebServer.h>
#include <Preferences.h>
#include <time.h>
#include <esp_sntp.h>

// ============================================================
// KATHERINE ACTIVITY 7
// ESP32 + DHT11 + PIR + 2 DIRECT LEDs + FIREBASE
// NO RELAY - NO SD CARD
// ============================================================

// ============================================================
// FIREBASE SETTINGS
// ============================================================

#define API_KEY "AIzaSyD4fQBHqGxOXbtpXe-BxHpEON9iOalgi3Y"
#define USER_EMAIL "macebulankatherinejoy1@gmail.com"
#define USER_PASSWORD "cge12345678"
#define DATABASE_URL "https://kath-aca01-default-rtdb.firebaseio.com"

// ============================================================
// WIFI PORTAL SETTINGS
// ============================================================

const char* AP_SSID = "Katherine_WiFi_";

// ============================================================
// HARDWARE PINS
// ============================================================

#define DHT_PIN 4
#define DHT_TYPE DHT11

#define PIR_PIN 27

#define LED1_PIN 25
#define LED2_PIN 26

#define PIR_ACTIVE HIGH

#define LED_ON HIGH
#define LED_OFF LOW

// ============================================================
// TIMING
// ============================================================

const unsigned long SAMPLE_INTERVAL_MS = 10000;
const unsigned long LED_POLL_INTERVAL_MS = 1000;
const unsigned long PIR_STABLE_INTERVAL_MS = 100;
const unsigned long STATUS_RETRY_INTERVAL_MS = 2000;

const uint32_t NTP_SYNC_INTERVAL_MS = 15000;

const long GMT_OFFSET_SEC = 8L * 60L * 60L;
const int DAYLIGHT_OFFSET_SEC = 0;

// ============================================================
// OBJECTS
// ============================================================

DHT dht(DHT_PIN, DHT_TYPE);

WebServer server(80);
Preferences preferences;

WiFiClientSecure ssl_client;

using AsyncClient = AsyncClientClass;
AsyncClient aClient(ssl_client);

UserAuth user_auth(
  API_KEY,
  USER_EMAIL,
  USER_PASSWORD
);

FirebaseApp app;
RealtimeDatabase Database;

// ============================================================
// VARIABLES
// ============================================================

// PIR STATES
bool motionDetected = false;
bool pirCandidateState = false;

unsigned long pirCandidateSince = 0;

// FIREBASE MOTION STATUS
bool motionStatusPublished = false;
bool lastPublishedMotion = false;

unsigned long lastMotionPublishMs = 0;

// MANUAL LED STATES
bool manualLed1 = false;
bool manualLed2 = false;

// ACTUAL LED STATES
bool actualLed1 = false;
bool actualLed2 = false;

// FIREBASE LED STATUS
bool led1StatusPublished = false;
bool led2StatusPublished = false;

// TIMERS
unsigned long lastSampleMs = 0;
unsigned long lastLedPollMs = 0;

// ============================================================
// TIME FUNCTIONS
// ============================================================

bool isValidEpoch(time_t epoch) {
  return epoch >= 1704067200;
}

String dateFromEpoch(time_t epoch) {
  struct tm timeinfo;
  localtime_r(&epoch, &timeinfo);

  char buffer[16];
  strftime(buffer, sizeof(buffer), "%Y-%m-%d", &timeinfo);

  return String(buffer);
}

String timeFromEpoch(time_t epoch) {
  struct tm timeinfo;
  localtime_r(&epoch, &timeinfo);

  char buffer[16];
  strftime(buffer, sizeof(buffer), "%H:%M:%S", &timeinfo);

  return String(buffer);
}

void initializeTime() {
  Serial.println();
  Serial.println("[NTP] Initializing Philippine Time...");

  configTime(
    GMT_OFFSET_SEC,
    DAYLIGHT_OFFSET_SEC,
    "pool.ntp.org",
    "time.google.com"
  );

  sntp_set_sync_interval(NTP_SYNC_INTERVAL_MS);
  sntp_restart();

  struct tm timeinfo;

  if (getLocalTime(&timeinfo, 15000)) {
    time_t now = time(nullptr);

    Serial.println("[NTP] Time synchronized.");
    Serial.println(
      dateFromEpoch(now) + " " + timeFromEpoch(now)
    );
  } else {
    Serial.println("[NTP WARNING] Initial synchronization failed.");
  }
}

// ============================================================
// WEBSITE FILE HANDLER
// ============================================================

void handleFile(String path, String contentType) {
  if (!LittleFS.exists(path)) {
    server.send(404, "text/plain", "File not found: " + path);
    Serial.println("[FILE ERROR] Missing: " + path);
    return;
  }

  File file = LittleFS.open(path, "r");

  if (!file) {
    server.send(500, "text/plain", "Unable to open file.");
    return;
  }

  server.streamFile(file, contentType);
  file.close();
}

// ============================================================
// WIFI PORTAL
// ============================================================

void startWiFiPortal() {
  Serial.println();
  Serial.println("====================================");
  Serial.println("[Wi-Fi] STARTING KATHERINE WIFI PORTAL");
  Serial.println("====================================");

  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);

  bool apStarted = WiFi.softAP(AP_SSID);

  if (!apStarted) {
    Serial.println("[Wi-Fi ERROR] Failed to start access point.");
    delay(3000);
    ESP.restart();
    return;
  }

  Serial.println("[Wi-Fi] Access Point Started.");
  Serial.print("[Wi-Fi] Name: ");
  Serial.println(AP_SSID);

  Serial.print("[Wi-Fi] Open browser: http://");
  Serial.println(WiFi.softAPIP());

  server.on("/", HTTP_GET, []() {
    handleFile("/wifi.html", "text/html");
  });

  server.on("/wifi.html", HTTP_GET, []() {
    handleFile("/wifi.html", "text/html");
  });

  server.on("/save", HTTP_POST, []() {
    String ssid = server.arg("ssid");
    String password = server.arg("pass");

    ssid.trim();

    if (ssid.length() == 0) {
      server.send(
        400,
        "text/plain",
        "WiFi network name is required."
      );
      return;
    }

    if (password.length() > 0 && password.length() < 8) {
      server.send(
        400,
        "text/plain",
        "WiFi password must be at least 8 characters."
      );
      return;
    }

    preferences.begin("wifi", false);
    preferences.putString("ssid", ssid);
    preferences.putString("password", password);
    preferences.end();

    server.send(
      200,
      "text/html",
      "<!DOCTYPE html><html><head>"
      "<meta name='viewport' content='width=device-width, initial-scale=1'>"
      "<title>WiFi Saved</title></head>"
      "<body style='font-family:Arial;text-align:center;padding:40px;"
      "background:#f7f0ff;color:#54208c;'>"
      "<h2>WiFi Settings Saved!</h2>"
      "<p>Katherine ESP32 is restarting.</p>"
      "<p>Please wait while it connects to your WiFi.</p>"
      "</body></html>"
    );

    Serial.println("[Wi-Fi] Credentials saved.");
    Serial.println("[Wi-Fi] Restarting...");

    delay(2000);
    ESP.restart();
  });

  server.onNotFound([]() {
    server.sendHeader(
      "Location",
      "http://192.168.4.1/",
      true
    );
    server.send(302, "text/plain", "");
  });

  server.begin();

  Serial.println("[WEB SERVER] WiFi portal ready.");

  while (true) {
    server.handleClient();
    delay(2);
  }
}

// ============================================================
// WIFI INITIALIZATION
// ============================================================

void initializeWiFi() {
  Serial.println();
  Serial.println("[Wi-Fi] Checking saved credentials...");

  preferences.begin("wifi", true);

  String savedSSID = preferences.getString("ssid", "");
  String savedPassword = preferences.getString("password", "");

  preferences.end();

  if (savedSSID.length() == 0) {
    Serial.println("[Wi-Fi] No saved credentials.");
    startWiFiPortal();
    return;
  }

  WiFi.mode(WIFI_STA);

  Serial.print("[Wi-Fi] Connecting to: ");
  Serial.println(savedSSID);

  WiFi.begin(
    savedSSID.c_str(),
    savedPassword.c_str()
  );

  unsigned long startTime = millis();

  while (
    WiFi.status() != WL_CONNECTED &&
    millis() - startTime < 20000
  ) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[Wi-Fi ERROR] Connection failed.");
    startWiFiPortal();
    return;
  }

  Serial.println("[Wi-Fi] Connected successfully!");
  Serial.print("[Wi-Fi] IP Address: ");
  Serial.println(WiFi.localIP());
}

// ============================================================
// FIREBASE INITIALIZATION
// ============================================================

void initializeFirebase() {
  Serial.println("[Firebase] Initializing...");

  ssl_client.setInsecure();

  initializeApp(
    aClient,
    app,
    getAuth(user_auth)
  );

  app.getApp<RealtimeDatabase>(Database);
  Database.url(DATABASE_URL);

  Serial.println("[Firebase] Initialization started.");
}

// ============================================================
// FIREBASE SENSOR UPLOAD
// ============================================================

bool uploadReading(float temperature, float humidity) {
  if (WiFi.status() != WL_CONNECTED || !app.ready()) {
    Serial.println("[Firebase] Not ready for sensor upload.");
    return false;
  }

  time_t now = time(nullptr);

  if (!isValidEpoch(now)) {
    Serial.println("[TIME ERROR] Invalid timestamp.");
    return false;
  }

  String path =
    "/ESP32_Data/" +
    dateFromEpoch(now) +
    "/" +
    timeFromEpoch(now);

  String json =
    "{\"temperature\":" +
    String(temperature, 2) +
    ",\"humidity\":" +
    String(humidity, 2) +
    "}";

  bool success = Database.set<object_t>(
    aClient,
    path,
    object_t(json)
  );

  if (success) {
    Serial.println("[Firebase] Sensor upload successful.");
    Serial.println("[Firebase] Path: " + path);
    return true;
  }

  Serial.printf(
    "[Firebase ERROR] Sensor: %d | %s\n",
    aClient.lastError().code(),
    aClient.lastError().message().c_str()
  );

  return false;
}

// ============================================================
// DHT11 SENSOR
// ============================================================

void sampleSensor() {
  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();

  if (isnan(temperature) || isnan(humidity)) {
    Serial.println("[DHT11 ERROR] Failed to read sensor.");
    return;
  }

  Serial.println();
  Serial.println("========== SENSOR READING ==========");

  Serial.printf("Temperature: %.1f C\n", temperature);
  Serial.printf("Humidity: %.1f %%\n", humidity);

  if (!isValidEpoch(time(nullptr))) {
    Serial.println("[TIME ERROR] Waiting for valid NTP time.");
    return;
  }

  uploadReading(temperature, humidity);

  Serial.println("====================================");
}

// ============================================================
// PIR MOTION DETECTION
// ============================================================

void readPirSensor() {
  bool rawMotion =
    (digitalRead(PIR_PIN) == PIR_ACTIVE);

  if (rawMotion != pirCandidateState) {
    pirCandidateState = rawMotion;
    pirCandidateSince = millis();
  }

  if (
    pirCandidateState != motionDetected &&
    millis() - pirCandidateSince >= PIR_STABLE_INTERVAL_MS
  ) {
    motionDetected = pirCandidateState;

    Serial.println();

    if (motionDetected) {
      Serial.println("[PIR] MOTION DETECTED!");
    } else {
      Serial.println("[PIR] NO MOTION.");
    }

    motionStatusPublished = false;

    // Update both LEDs immediately.
    applyLEDOutputs();
  }
}

// ============================================================
// FIREBASE MOTION STATUS
// ============================================================

void publishMotionStatus() {
  if (!app.ready()) return;

  bool needsPublish =
    !motionStatusPublished ||
    lastPublishedMotion != motionDetected;

  if (!needsPublish) {
    if (
      millis() - lastMotionPublishMs <
      STATUS_RETRY_INTERVAL_MS
    ) {
      return;
    }

    // Periodic refresh in case the database value
    // was changed externally.
  }

  bool success = Database.set<bool>(
    aClient,
    "/Motion_Status/detected",
    motionDetected
  );

  lastMotionPublishMs = millis();

  if (success) {
    lastPublishedMotion = motionDetected;
    motionStatusPublished = true;

    Serial.print("[Firebase] Motion status updated: ");
    Serial.println(
      motionDetected ? "MOTION DETECTED" : "NO MOTION"
    );
  } else {
    motionStatusPublished = false;

    Serial.printf(
      "[Firebase ERROR] Motion: %d | %s\n",
      aClient.lastError().code(),
      aClient.lastError().message().c_str()
    );
  }
}

// ============================================================
// READ MANUAL LED CONTROLS FROM FIREBASE
// ============================================================

void readManualLEDControls() {
  if (!app.ready()) return;

  // ---------------- LED1 ----------------

  bool led1Command = Database.get<bool>(
    aClient,
    "/LED_Control/LED1"
  );

  int led1Error = aClient.lastError().code();

  if (led1Error == 0) {
    if (manualLed1 != led1Command) {
      manualLed1 = led1Command;

      Serial.print("[MANUAL CONTROL] LED1 = ");
      Serial.println(manualLed1 ? "ON" : "OFF");

      applyLEDOutputs();
    }
  } else {
    Serial.printf(
      "[FIREBASE ERROR] LED1 read: %d | %s\n",
      led1Error,
      aClient.lastError().message().c_str()
    );
  }

  delay(20);

  // ---------------- LED2 ----------------

  bool led2Command = Database.get<bool>(
    aClient,
    "/LED_Control/LED2"
  );

  int led2Error = aClient.lastError().code();

  if (led2Error == 0) {
    if (manualLed2 != led2Command) {
      manualLed2 = led2Command;

      Serial.print("[MANUAL CONTROL] LED2 = ");
      Serial.println(manualLed2 ? "ON" : "OFF");

      applyLEDOutputs();
    }
  } else {
    Serial.printf(
      "[FIREBASE ERROR] LED2 read: %d | %s\n",
      led2Error,
      aClient.lastError().message().c_str()
    );
  }
}

// ============================================================
// APPLY LED LOGIC
// ============================================================

void applyLEDOutputs() {
  // PIR motion automatically turns BOTH LEDs ON.
  //
  // Without motion:
  // LED1 follows manualLed1.
  // LED2 follows manualLed2.

  bool newLed1 = motionDetected || manualLed1;
  bool newLed2 = motionDetected || manualLed2;

  // LED1 INDEPENDENT OUTPUT
  if (newLed1 != actualLed1) {
    actualLed1 = newLed1;

    digitalWrite(
      LED1_PIN,
      actualLed1 ? LED_ON : LED_OFF
    );

    led1StatusPublished = false;

    Serial.print("[LED1 OUTPUT] ");
    Serial.println(actualLed1 ? "ON" : "OFF");
  }

  // LED2 INDEPENDENT OUTPUT
  if (newLed2 != actualLed2) {
    actualLed2 = newLed2;

    digitalWrite(
      LED2_PIN,
      actualLed2 ? LED_ON : LED_OFF
    );

    led2StatusPublished = false;

    Serial.print("[LED2 OUTPUT] ");
    Serial.println(actualLed2 ? "ON" : "OFF");
  }
}

// ============================================================
// PUBLISH ACTUAL LED STATUS TO FIREBASE
// ============================================================

void publishLEDStatus() {
  if (!app.ready()) return;

  // ACTUAL LED1 STATUS
  if (!led1StatusPublished) {
    bool success = Database.set<bool>(
      aClient,
      "/LED_Status/LED1",
      actualLed1
    );

    if (success) {
      led1StatusPublished = true;

      Serial.print("[Firebase] LED1 actual status: ");
      Serial.println(actualLed1 ? "ON" : "OFF");
    } else {
      Serial.printf(
        "[Firebase ERROR] LED1 status: %d | %s\n",
        aClient.lastError().code(),
        aClient.lastError().message().c_str()
      );
    }
  }

  // ACTUAL LED2 STATUS
  if (!led2StatusPublished) {
    bool success = Database.set<bool>(
      aClient,
      "/LED_Status/LED2",
      actualLed2
    );

    if (success) {
      led2StatusPublished = true;

      Serial.print("[Firebase] LED2 actual status: ");
      Serial.println(actualLed2 ? "ON" : "OFF");
    } else {
      Serial.printf(
        "[Firebase ERROR] LED2 status: %d | %s\n",
        aClient.lastError().code(),
        aClient.lastError().message().c_str()
      );
    }
  }
}

// ============================================================
// LOCAL WEBSITE ROUTES
// ============================================================

void setupWebRoutes() {
  server.on("/", HTTP_GET, []() {
    handleFile("/index.html", "text/html");
  });

  server.on("/index.html", HTTP_GET, []() {
    handleFile("/index.html", "text/html");
  });

  server.on("/style.css", HTTP_GET, []() {
    handleFile("/style.css", "text/css");
  });

  server.on("/app.js", HTTP_GET, []() {
    handleFile("/app.js", "application/javascript");
  });

  server.on("/wifi.html", HTTP_GET, []() {
    handleFile("/wifi.html", "text/html");
  });

  server.onNotFound([]() {
    server.send(404, "text/plain", "404 - Page not found");
  });

  server.begin();

  Serial.println("[WEB SERVER] Started.");
}

// ============================================================
// LITTLEFS INITIALIZATION
// ============================================================

void initializeLittleFS() {
  Serial.println("[LittleFS] Mounting filesystem...");

  if (!LittleFS.begin(true)) {
    Serial.println("[LittleFS ERROR] Mount failed.");
    return;
  }

  Serial.println("[LittleFS] Mounted successfully.");

  Serial.println(
    LittleFS.exists("/index.html")
      ? "  index.html FOUND"
      : "  index.html MISSING"
  );

  Serial.println(
    LittleFS.exists("/style.css")
      ? "  style.css FOUND"
      : "  style.css MISSING"
  );

  Serial.println(
    LittleFS.exists("/app.js")
      ? "  app.js FOUND"
      : "  app.js MISSING"
  );

  Serial.println(
    LittleFS.exists("/wifi.html")
      ? "  wifi.html FOUND"
      : "  wifi.html MISSING"
  );
}

// ============================================================
// SETUP
// ============================================================

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("======================================");
  Serial.println("       KATHERINE ACTIVITY 7");
  Serial.println(" ESP32 + DHT11 + PIR + 2 LEDs");
  Serial.println(" NO RELAY - FIREBASE CONTROL");
  Serial.println("======================================");

  // ---------------- LED INITIALIZATION ----------------

  pinMode(LED1_PIN, OUTPUT);
  pinMode(LED2_PIN, OUTPUT);

  digitalWrite(LED1_PIN, LED_OFF);
  digitalWrite(LED2_PIN, LED_OFF);

  actualLed1 = false;
  actualLed2 = false;

  Serial.println("[LED] LED1 initialized on GPIO 25.");
  Serial.println("[LED] LED2 initialized on GPIO 26.");

  // ---------------- PIR INITIALIZATION ----------------

  pinMode(PIR_PIN, INPUT);

  bool initialMotion =
    (digitalRead(PIR_PIN) == PIR_ACTIVE);

  motionDetected = initialMotion;
  pirCandidateState = initialMotion;
  pirCandidateSince = millis();

  Serial.println("[PIR] Initialized on GPIO 27.");

  Serial.print("[PIR] Initial state: ");
  Serial.println(
    motionDetected ? "MOTION DETECTED" : "NO MOTION"
  );

  // ---------------- DHT11 INITIALIZATION ----------------

  dht.begin();

  Serial.println("[DHT11] Initialized on GPIO 4.");

  // ---------------- LITTLEFS ----------------

  initializeLittleFS();

  // ---------------- WIFI ----------------

  initializeWiFi();

  // ---------------- NTP ----------------

  initializeTime();

  // ---------------- FIREBASE ----------------

  initializeFirebase();

  // ---------------- WEBSITE ----------------

  setupWebRoutes();

  lastSampleMs = millis() - SAMPLE_INTERVAL_MS;
  lastLedPollMs = millis();

  Serial.println();
  Serial.println("======================================");
  Serial.println("[SYSTEM] KATHERINE ACTIVITY 7 READY");

  Serial.print("[WEBSITE] http://");
  Serial.println(WiFi.localIP());

  Serial.println("[DHT11] GPIO 4");
  Serial.println("[PIR] GPIO 27");
  Serial.println("[LED1] GPIO 25");
  Serial.println("[LED2] GPIO 26");

  Serial.println("[NTP] Philippine Time UTC+8");
  Serial.println("[SENSOR] Upload interval: 10 seconds");
  Serial.println("[LED] Firebase polling: 1000 milliseconds");

  Serial.println("[FIREBASE] Waiting for authentication...");
  Serial.println("======================================");
}

// ============================================================
// LOOP
// ============================================================

void loop() {
  // FIREBASE BACKGROUND PROCESSING
  app.loop();

  // WEBSITE REQUESTS
  server.handleClient();

  // READ PIR SENSOR
  readPirSensor();

  // APPLY LOCAL LED LOGIC EVEN IF FIREBASE IS NOT READY
  applyLEDOutputs();

  // FIREBASE OPERATIONS
  if (app.ready()) {

    // PUBLISH PIR STATUS
    publishMotionStatus();

    // READ MANUAL LED COMMANDS
    if (
      millis() - lastLedPollMs >= LED_POLL_INTERVAL_MS
    ) {
      lastLedPollMs = millis();

      readManualLEDControls();
    }

    // PUBLISH ACTUAL LED STATES
    publishLEDStatus();
  }

  // DHT11 SENSOR READING EVERY 10 SECONDS
  if (
    millis() - lastSampleMs >= SAMPLE_INTERVAL_MS
  ) {
    lastSampleMs = millis();

    sampleSensor();
  }

  delay(2);
}

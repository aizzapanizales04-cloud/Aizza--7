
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
// FIREBASE SETTINGS
// ============================================================

#define API_KEY "AIzaSyCmdlAD8VWAhfQH_sS7ACSviLWF3M8IGak"


#define USER_EMAIL "aizzapanizales04@gmail.com"
#define USER_PASSWORD "aizpani123@"

#define DATABASE_URL \
  "https://aizza-3d822-default-rtdb.firebaseio.com"

// ============================================================
// WIFI PORTAL SETTINGS
// ============================================================

const char* AP_SSID = "Aizza ESP";

// ============================================================
// HARDWARE PINS
// ============================================================

#define DHT_PIN 4
#define DHT_TYPE DHT11

#define PIR_PIN 27

#define LED1_PIN 25
#define LED2_PIN 26

// Direct LED output: HIGH = ON, LOW = OFF
#define LED_ON HIGH
#define LED_OFF LOW

// PIR module output: HIGH = motion detected
#define PIR_ACTIVE HIGH

// ============================================================
// TIMING
// ============================================================

const unsigned long SAMPLE_INTERVAL_MS = 10000;
const unsigned long CONTROL_SYNC_INTERVAL_MS = 1000;

const uint32_t NTP_SYNC_INTERVAL_MS = 15000;

// Philippine Time UTC+8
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

// Website manual settings
bool manualLed1 = false;
bool manualLed2 = false;

// PIR sensor state
bool motionDetected = false;

// Actual physical LED states
bool led1State = false;
bool led2State = false;

// Firebase status tracking
bool led1StatusPublished = false;
bool led2StatusPublished = false;
bool motionStatusPublished = false;

bool lastPublishedLed1 = false;
bool lastPublishedLed2 = false;
bool lastPublishedMotion = false;

// Timers
unsigned long lastSampleMs = 0;
unsigned long lastControlSyncMs = 0;

// ============================================================
// TIME FUNCTIONS - NTP
// ============================================================

bool isValidEpoch(time_t epoch) {
  return epoch >= 1704067200;
}

String dateFromEpoch(time_t epoch) {

  struct tm timeinfo;

  localtime_r(&epoch, &timeinfo);

  char buffer[16];

  strftime(
    buffer,
    sizeof(buffer),
    "%Y-%m-%d",
    &timeinfo
  );

  return String(buffer);
}

String timeFromEpoch(time_t epoch) {

  struct tm timeinfo;

  localtime_r(&epoch, &timeinfo);

  char buffer[16];

  strftime(
    buffer,
    sizeof(buffer),
    "%H:%M:%S",
    &timeinfo
  );

  return String(buffer);
}

void initializeTime() {

  Serial.println();
  Serial.println("[NTP] Initializing time synchronization...");

  configTime(
    GMT_OFFSET_SEC,
    DAYLIGHT_OFFSET_SEC,
    "pool.ntp.org",
    "time.google.com"
  );

  sntp_set_sync_interval(NTP_SYNC_INTERVAL_MS);
  sntp_restart();

  Serial.println("[NTP] Philippine Time UTC+8 configured.");

  struct tm timeinfo;

  Serial.println("[NTP] Waiting for synchronization...");

  if (getLocalTime(&timeinfo, 15000)) {

    time_t now = time(nullptr);

    Serial.println("[NTP] Time synchronized.");

    Serial.println(
      dateFromEpoch(now) + " " + timeFromEpoch(now)
    );

  } else {

    Serial.println("[NTP WARNING] Initial synchronization failed.");
    Serial.println("[NTP] The ESP32 will continue running.");

  }

}

// ============================================================
// WEBSITE FILE HANDLER
// ============================================================

void handleFile(String path, String contentType) {

  if (!LittleFS.exists(path)) {

    server.send(
      404,
      "text/plain",
      "File not found: " + path
    );

    Serial.println("[FILE ERROR] Missing: " + path);

    return;
  }

  File file = LittleFS.open(path, "r");

  server.streamFile(file, contentType);

  file.close();

}

// ============================================================
// WIFI PORTAL
// ============================================================

void startWiFiPortal() {

  Serial.println();
  Serial.println("====================================");
  Serial.println("[Wi-Fi] STARTING AIZZA WIFI PORTAL");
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

  // WiFi configuration page
  server.on("/", HTTP_GET, []() {

    handleFile("/wifi.html", "text/html");

  });

  // Save WiFi credentials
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

    Serial.println("[Wi-Fi] Saving credentials...");

    preferences.begin("wifi", false);

    preferences.putString("ssid", ssid);
    preferences.putString("password", password);

    preferences.end();

    server.send(
      200,
      "text/html",
      "<!DOCTYPE html>"
      "<html><head>"
      "<meta name='viewport' content='width=device-width, initial-scale=1'>"
      "<title>WiFi Saved</title>"
      "</head>"
      "<body style='font-family:Arial;text-align:center;padding:40px;"
      "background:#fff0f6;color:#c02670;'>"
      "<h2>WiFi Settings Saved! 💗</h2>"
      "<p>Aizza ESP32 is restarting.</p>"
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

    server.send(
      302,
      "text/plain",
      ""
    );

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

  String savedSSID =
    preferences.getString("ssid", "");

  String savedPassword =
    preferences.getString("password", "");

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
    Serial.println("[Wi-Fi] Opening setup portal.");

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

  if (WiFi.status() != WL_CONNECTED) {

    Serial.println("[Firebase] No WiFi connection.");

    return false;
  }

  if (!app.ready()) {

    Serial.println("[Firebase] Authentication not ready.");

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
    "[Firebase ERROR] Code: %d | %s\n",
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

    Serial.println(
      "[DHT11 ERROR] Failed to read sensor. Check wiring."
    );

    return;
  }

  Serial.println();
  Serial.println("========== SENSOR READING ==========");

  Serial.printf(
    "Temperature: %.1f C\n",
    temperature
  );

  Serial.printf(
    "Humidity: %.1f %%\n",
    humidity
  );

  if (!isValidEpoch(time(nullptr))) {

    Serial.println("[TIME ERROR] Waiting for valid NTP time.");

    return;
  }

  uploadReading(temperature, humidity);

  Serial.println("====================================");

}

// ============================================================
// APPLY LED OUTPUTS
// ============================================================

// Motion always turns BOTH LEDs ON.
// When there is no motion, each LED follows its manual setting.

void applyLedOutputs() {

  bool newLed1State = motionDetected || manualLed1;
  bool newLed2State = motionDetected || manualLed2;

  if (newLed1State != led1State) {

    led1State = newLed1State;

    digitalWrite(
      LED1_PIN,
      led1State ? LED_ON : LED_OFF
    );

    Serial.printf(
      "[LED 1] %s\n",
      led1State ? "ON" : "OFF"
    );

  }

  if (newLed2State != led2State) {

    led2State = newLed2State;

    digitalWrite(
      LED2_PIN,
      led2State ? LED_ON : LED_OFF
    );

    Serial.printf(
      "[LED 2] %s\n",
      led2State ? "ON" : "OFF"
    );

  }

}

// ============================================================
// PIR MOTION DETECTION
// ============================================================

void readPirSensor() {

  bool currentMotion =
    (digitalRead(PIR_PIN) == PIR_ACTIVE);

  if (currentMotion != motionDetected) {

    motionDetected = currentMotion;

    Serial.println();

    if (motionDetected) {

      Serial.println("[PIR] MOTION DETECTED!");
      Serial.println("[PIR] Both LEDs will turn ON.");

    } else {

      Serial.println("[PIR] NO MOTION.");
      Serial.println("[PIR] Returning to manual LED settings.");

    }

    // Apply automatic LED behavior immediately
    applyLedOutputs();

  }

}

// ============================================================
// FIREBASE STATUS PUBLISHING
// ============================================================

void publishMotionStatus() {

  if (!app.ready()) return;

  if (
    !motionStatusPublished ||
    lastPublishedMotion != motionDetected
  ) {

    bool success = Database.set<bool>(
      aClient,
      "/Motion_Status/detected",
      motionDetected
    );

    if (success) {

      lastPublishedMotion = motionDetected;
      motionStatusPublished = true;

      Serial.println("[Firebase] Motion status updated.");

    } else {

      Serial.printf(
        "[Firebase ERROR] Motion status: %d | %s\n",
        aClient.lastError().code(),
        aClient.lastError().message().c_str()
      );

    }

  }

}

void publishLedStatuses() {

  if (!app.ready()) return;

  // LED 1 actual status
  if (
    !led1StatusPublished ||
    lastPublishedLed1 != led1State
  ) {

    bool success = Database.set<bool>(
      aClient,
      "/LED_Status/LED1",
      led1State
    );

    if (success) {

      lastPublishedLed1 = led1State;
      led1StatusPublished = true;

      Serial.println("[Firebase] LED1 actual status updated.");

    } else {

      Serial.printf(
        "[Firebase ERROR] LED1 status: %d | %s\n",
        aClient.lastError().code(),
        aClient.lastError().message().c_str()
      );

    }

  }

  // LED 2 actual status
  if (
    !led2StatusPublished ||
    lastPublishedLed2 != led2State
  ) {

    bool success = Database.set<bool>(
      aClient,
      "/LED_Status/LED2",
      led2State
    );

    if (success) {

      lastPublishedLed2 = led2State;
      led2StatusPublished = true;

      Serial.println("[Firebase] LED2 actual status updated.");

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
// FIREBASE MANUAL LED CONTROL SYNCHRONIZATION
// ============================================================

void syncManualLedControls() {

  if (WiFi.status() != WL_CONNECTED) return;

  if (!app.ready()) return;

  // READ MANUAL LED 1 SETTING
  bool led1Command = Database.get<bool>(
    aClient,
    "/LED_Control/LED1"
  );

  if (aClient.lastError().code() != 0) {

    Serial.printf(
      "[Firebase ERROR] LED1 command read: %d | %s\n",
      aClient.lastError().code(),
      aClient.lastError().message().c_str()
    );

    return;
  }

  // READ MANUAL LED 2 SETTING
  bool led2Command = Database.get<bool>(
    aClient,
    "/LED_Control/LED2"
  );

  if (aClient.lastError().code() != 0) {

    Serial.printf(
      "[Firebase ERROR] LED2 command read: %d | %s\n",
      aClient.lastError().code(),
      aClient.lastError().message().c_str()
    );

    return;
  }

  // UPDATE MANUAL SETTINGS
  if (manualLed1 != led1Command) {

    manualLed1 = led1Command;

    Serial.printf(
      "[MANUAL CONTROL] LED1 setting: %s\n",
      manualLed1 ? "ON" : "OFF"
    );

  }

  if (manualLed2 != led2Command) {

    manualLed2 = led2Command;

    Serial.printf(
      "[MANUAL CONTROL] LED2 setting: %s\n",
      manualLed2 ? "ON" : "OFF"
    );

  }

  // Recalculate actual outputs
  applyLedOutputs();

  Serial.println("[Firebase] Manual LED controls synchronized.");

}

// ============================================================
// LOCAL WEBSITE ROUTES
// ============================================================

void setupWebRoutes() {

  // Main dashboard
  server.on("/", HTTP_GET, []() {

    handleFile("/index.html", "text/html");

  });

  // CSS
  server.on("/style.css", HTTP_GET, []() {

    handleFile("/style.css", "text/css");

  });

  // JavaScript
  server.on("/app.js", HTTP_GET, []() {

    handleFile("/app.js", "application/javascript");

  });

  // WiFi page
  server.on("/wifi.html", HTTP_GET, []() {

    handleFile("/wifi.html", "text/html");

  });

  // Actual LED and motion status
  server.on("/led-status", HTTP_GET, []() {

    String json = "{";

    json += "\"LED1\":";
    json += led1State ? "true" : "false";

    json += ",\"LED2\":";
    json += led2State ? "true" : "false";

    json += ",\"manualLED1\":";
    json += manualLed1 ? "true" : "false";

    json += ",\"manualLED2\":";
    json += manualLed2 ? "true" : "false";

    json += ",\"motion\":";
    json += motionDetected ? "true" : "false";

    json += "}";

    server.send(
      200,
      "application/json",
      json
    );

  });

  // Local manual LED control
  server.on("/led", HTTP_GET, []() {

    if (
      !server.hasArg("led") ||
      !server.hasArg("state")
    ) {

      server.send(
        400,
        "application/json",
        "{\"success\":false,\"message\":\"Missing parameters\"}"
      );

      return;
    }

    int ledNumber = server.arg("led").toInt();

    String state = server.arg("state");
    state.toLowerCase();

    if (ledNumber != 1 && ledNumber != 2) {

      server.send(
        400,
        "application/json",
        "{\"success\":false,\"message\":\"Invalid LED\"}"
      );

      return;
    }

    if (state != "on" && state != "off") {

      server.send(
        400,
        "application/json",
        "{\"success\":false,\"message\":\"Invalid state\"}"
      );

      return;
    }

    bool newManualState = (state == "on");

    String firebasePath =
      ledNumber == 1
        ? "/LED_Control/LED1"
        : "/LED_Control/LED2";

    if (ledNumber == 1) {
      manualLed1 = newManualState;
    } else {
      manualLed2 = newManualState;
    }

    applyLedOutputs();

    bool firebaseSaved = false;

    if (app.ready()) {

      firebaseSaved = Database.set<bool>(
        aClient,
        firebasePath,
        newManualState
      );

    }

    String json = "{\"success\":true,";

    json += "\"led\":";
    json += String(ledNumber);

    json += ",\"manualState\":\"";
    json += state;
    json += "\"";

    json += ",\"actualState\":";
    json +=
      (ledNumber == 1 ? led1State : led2State)
        ? "true"
        : "false";

    json += ",\"firebaseSaved\":";
    json += firebaseSaved ? "true" : "false";

    json += "}";

    server.send(
      200,
      "application/json",
      json
    );

  });

  // Unknown pages
  server.onNotFound([]() {

    server.send(
      404,
      "text/plain",
      "404 - Page not found"
    );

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

  Serial.println("====================================");
  Serial.println("       AIZZA ACTIVITY 7");
  Serial.println(" ESP32 + DHT11 + PIR + TWO LEDS");
  Serial.println("====================================");

  // ==========================================
  // INITIALIZE LED PINS
  // ==========================================

  pinMode(LED1_PIN, OUTPUT);
  pinMode(LED2_PIN, OUTPUT);

  digitalWrite(LED1_PIN, LED_OFF);
  digitalWrite(LED2_PIN, LED_OFF);

  led1State = false;
  led2State = false;

  Serial.println("[LED] Both LEDs initialized OFF.");

  // ==========================================
  // INITIALIZE PIR SENSOR
  // ==========================================

  pinMode(PIR_PIN, INPUT);

  motionDetected =
    (digitalRead(PIR_PIN) == PIR_ACTIVE);

  Serial.println("[PIR] Motion sensor initialized.");

  // ==========================================
  // INITIALIZE DHT11
  // ==========================================

  dht.begin();

  Serial.println("[DHT11] Initialized.");

  // ==========================================
  // INITIALIZE LITTLEFS
  // ==========================================

  initializeLittleFS();

  // ==========================================
  // CONNECT WIFI OR START PORTAL
  // ==========================================

  initializeWiFi();

  // ==========================================
  // INITIALIZE NTP
  // ==========================================

  initializeTime();

  // ==========================================
  // INITIALIZE FIREBASE
  // ==========================================

  initializeFirebase();

  // ==========================================
  // START WEBSITE
  // ==========================================

  setupWebRoutes();

  Serial.println();

  Serial.println("====================================");
  Serial.println("[SYSTEM] ACTIVITY 7 READY");

  Serial.print("[WEBSITE] http://");
  Serial.println(WiFi.localIP());

  Serial.println("[PIR] GPIO 27");
  Serial.println("[LED 1] GPIO 25");
  Serial.println("[LED 2] GPIO 26");

  Serial.println("[NTP] Philippine Time UTC+8");
  Serial.println("[SENSOR] Upload interval: 10 seconds");
  Serial.println("[FIREBASE] Control sync: 1 second");

  Serial.println("[MODE] motion_off + independent");

  Serial.println("[Firebase] Waiting for authentication...");

  Serial.println("====================================");

}

// ============================================================
// LOOP
// ============================================================

void loop() {

  // Firebase background processing
  app.loop();

  // Handle website requests
  server.handleClient();

  // ==========================================
  // PIR SENSOR CHECK
  // ==========================================

  readPirSensor();

  // ==========================================
  // FIREBASE STATUS UPDATE
  // ==========================================

  if (app.ready()) {

    publishMotionStatus();

    publishLedStatuses();

  }

  // ==========================================
  // FIREBASE MANUAL CONTROL SYNC
  // ==========================================

  if (
    millis() - lastControlSyncMs >= CONTROL_SYNC_INTERVAL_MS
  ) {

    lastControlSyncMs = millis();

    syncManualLedControls();

    // Publish after applying new manual settings
    publishLedStatuses();

    publishMotionStatus();

  }

  // ==========================================
  // DHT11 SENSOR READING
  // ==========================================

  if (
    millis() - lastSampleMs >= SAMPLE_INTERVAL_MS
  ) {

    lastSampleMs = millis();

    sampleSensor();

  }

  delay(2);

}

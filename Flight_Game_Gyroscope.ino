#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <math.h>

// ---------- Connection options ----------
const bool USE_WIFI   = true;    // serve tilt over Wi-Fi  (game: ESP32 (Wi-Fi))
const bool USE_SERIAL = true;   // print tilt over USB    (game: ESP32 (Web Serial)); off while debugging

// ---------- Wi-Fi ----------
const char* WIFI_SSID     = "WIFI NAME";
const char* WIFI_PASSWORD = "WIFI PASSWORD";
const char* MDNS_NAME     = "planegame";   // board is reachable at planegame.local
WebServer server(80);

// ---------- Pins and I2C ----------
const int SDA_PIN = 8;
const int SCL_PIN = 9;
const uint8_t MPU_ADDR = 0x68;   // AD0 low = 0x68, high = 0x69

// ---------- MPU6050 registers ----------
const uint8_t REG_PWR_MGMT_1   = 0x6B;
const uint8_t REG_SMPLRT_DIV   = 0x19;
const uint8_t REG_CONFIG       = 0x1A;
const uint8_t REG_GYRO_CONFIG  = 0x1B;
const uint8_t REG_ACCEL_CONFIG = 0x1C;
const uint8_t REG_ACCEL_XOUT_H = 0x3B;   // 14 bytes: accel XYZ, temp, gyro XYZ
const uint8_t REG_WHO_AM_I     = 0x75;

// Scale factors for the ranges set in setup()
const float ACC_LSB_PER_G   = 8192.0f;  // ±4 g
const float GYR_LSB_PER_DPS = 32.8f;    // ±1000 °/s

// ---------- Tuning ----------
const float FILTER_GYRO_WEIGHT = 0.98f;    // higher = trust gyro more
const float PITCH_SIGN = 1.0f;             // set to -1 if nose-up reads negative
const float ROLL_SIGN  = 1.0f;            // set to -1 if right tilt reads negative
const bool  SWAP_AXES  = true;             // true = front tilt shows up as the second number
const float DEAD_ZONE  = 0.3f;             // degrees; hides small jitter
const unsigned long SEND_INTERVAL_MS = 20; // 50 updates per second

float pitchAngle = 0, rollAngle = 0;
float gyroBiasX = 0, gyroBiasY = 0;
unsigned long lastMicros = 0;
unsigned long lastSend = 0;
char latestLine[32] = "0.0,0.0";           // last "first,second" value

struct Raw { int16_t ax, ay, az, gx, gy, gz; };

bool writeReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

bool readBytes(uint8_t reg, uint8_t* buf, uint8_t len) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MPU_ADDR, len) != len) return false;
  for (uint8_t i = 0; i < len; i++) buf[i] = Wire.read();
  return true;
}

bool readImu(Raw& r) {
  uint8_t b[14];
  if (!readBytes(REG_ACCEL_XOUT_H, b, 14)) return false;
  r.ax = (int16_t)((b[0]  << 8) | b[1]);
  r.ay = (int16_t)((b[2]  << 8) | b[3]);
  r.az = (int16_t)((b[4]  << 8) | b[5]);
  // b[6], b[7] = temperature (not used)
  r.gx = (int16_t)((b[8]  << 8) | b[9]);
  r.gy = (int16_t)((b[10] << 8) | b[11]);
  r.gz = (int16_t)((b[12] << 8) | b[13]);
  return true;
}

// Tilt angles from gravity (accelerometer only). Noisy but drift-free.
void accelAngles(const Raw& r, float& pitchDeg, float& rollDeg) {
  float ax = r.ax / ACC_LSB_PER_G;
  float ay = r.ay / ACC_LSB_PER_G;
  float az = r.az / ACC_LSB_PER_G;
  rollDeg  = atan2(ay, az) * 180.0f / PI;
  pitchDeg = atan2(-ax, sqrt(ay * ay + az * az)) * 180.0f / PI;
}

// HTTP handler: the game requests http://planegame.local/tilt and reads "pitch,roll"
void handleTilt() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain", latestLine);
}

// Connects to Wi-Fi, announces planegame.local, and starts the web server.
bool connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);   // lower radio power = smaller current spikes
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print("Connecting to Wi-Fi");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
    delay(300);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Wi-Fi failed - continuing without Wi-Fi");
    return false;
  }
  Serial.println("Wi-Fi connected...");

  WiFi.setSleep(false);   // lower latency for the game

  if (MDNS.begin(MDNS_NAME)) {
    Serial.printf("mDNS ready: http://%s.local/tilt\n", MDNS_NAME);
  } else {
    Serial.println("mDNS failed - use the IP below instead");
  }

  server.on("/tilt", handleTilt);
  server.begin();

  Serial.print("ESP32 IP (backup): ");
  Serial.println(WiFi.localIP());
  return true;
}

void setup() {
  Serial.begin(115200);

  // Wait up to 5 seconds for the USB serial port to connect,
  // so the boot messages are not lost
  unsigned long waitStart = millis();
  while (!Serial && millis() - waitStart < 5000) delay(10);
  delay(500);

  Serial.println();
  Serial.println("=== ESP32 Plane Game boot ===");

  if (USE_WIFI) connectWifi();

  // ----- Sensor -----
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(100000);   // same speed as the working test sketch

  uint8_t id = 0;
  bool ok = false;
  for (int attempt = 0; attempt < 5 && !ok; attempt++) {
    ok = readBytes(REG_WHO_AM_I, &id, 1);
    if (!ok) {
      Serial.printf("Attempt %d: I2C read failed\n", attempt + 1);
      delay(200);
    }
  }
  if (!ok || id != 0x68) {
    Serial.printf("MPU6050 not found (WHO_AM_I=0x%02X)\n", id);
    while (1) delay(1000);
  }

  // Wake the sensor (it starts in sleep mode)
  writeReg(REG_PWR_MGMT_1, 0x00);
  delay(100);

  writeReg(REG_SMPLRT_DIV,   0x09);  // 1 kHz / (1+9) = 100 Hz
  writeReg(REG_CONFIG,       0x03);  // low-pass filter to reduce noise
  writeReg(REG_GYRO_CONFIG,  0x10);  // ±1000 °/s
  writeReg(REG_ACCEL_CONFIG, 0x08);  // ±4 g
  delay(50);

  // Measure gyro bias while the board is still (2 seconds)
  Serial.println("Calibrating - keep the board still");
  long sumX = 0, sumY = 0;
  int count = 0;
  unsigned long start = millis();
  while (millis() - start < 2000) {
    Raw r;
    if (readImu(r)) {
      sumX += r.gx;
      sumY += r.gy;
      count++;
    }
    delay(5);
  }
  if (count > 0) {
    gyroBiasX = (sumX / (float)count) / GYR_LSB_PER_DPS;
    gyroBiasY = (sumY / (float)count) / GYR_LSB_PER_DPS;
  }

  // Start the filter from the accelerometer's reading
  Raw r;
  if (readImu(r)) accelAngles(r, pitchAngle, rollAngle);

  lastMicros = micros();
  lastSend = millis();
  Serial.println(USE_WIFI ? "Ready. In the game, enter planegame.local"
                          : "Ready. Open the game and choose ESP32 (Web Serial).");
}

void loop() {
  if (USE_WIFI) server.handleClient();   // answer requests from the game

  Raw r;
  if (!readImu(r)) {
    delay(5);
    return;
  }

  unsigned long now = micros();
  float dt = (now - lastMicros) / 1000000.0f;
  lastMicros = now;
  if (dt <= 0 || dt > 0.2f) dt = 0.01f;

  // Gyro rates in degrees per second, with bias removed
  float rateRoll  = r.gx / GYR_LSB_PER_DPS - gyroBiasX;
  float ratePitch = r.gy / GYR_LSB_PER_DPS - gyroBiasY;

  float accPitch, accRoll;
  accelAngles(r, accPitch, accRoll);

  // Complementary filter: gyro for quick changes, accelerometer for long-term stability
  rollAngle  = FILTER_GYRO_WEIGHT * (rollAngle  + rateRoll  * dt) + (1.0f - FILTER_GYRO_WEIGHT) * accRoll;
  pitchAngle = FILTER_GYRO_WEIGHT * (pitchAngle + ratePitch * dt) + (1.0f - FILTER_GYRO_WEIGHT) * accPitch;

  // Update the output at 50 Hz
  unsigned long ms = millis();
  if (ms - lastSend >= SEND_INTERVAL_MS) {
    lastSend = ms;
    float p = pitchAngle * PITCH_SIGN;
    float q = rollAngle * ROLL_SIGN;
    if (fabs(p) < DEAD_ZONE) p = 0;
    if (fabs(q) < DEAD_ZONE) q = 0;

    // The game reads the first number as pitch and the second as roll
    float first  = SWAP_AXES ? q : p;
    float second = SWAP_AXES ? p : q;

    snprintf(latestLine, sizeof(latestLine), "%.1f,%.1f", first, second);
    if (USE_SERIAL) Serial.println(latestLine);
  }

  delay(5);
}
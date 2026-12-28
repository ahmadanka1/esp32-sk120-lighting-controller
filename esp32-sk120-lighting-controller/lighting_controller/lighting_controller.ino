// 12 V lighting controller: ESP32 + XY-SK120 (Modbus) + relay fan
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <ESPmDNS.h>
#include "secrets.h"
#include "page.h"

const int PIN_RX = 16, PIN_TX = 17, PIN_FAN = 25;
const bool RELAY_ACTIVE_LOW = false;   // true if the relay clicks on when the pin is LOW

WebServer server(80);
Preferences prefs;

// settings (saved)
float vset = 10.0, iset = 6.0, cutV = 7.0, backV = 12.0, fanTemp = 45;
bool want = true, lowBatt = false;
int fanMode = 2;                       // 0 off, 1 on, 2 auto

// readings
float vbat = 0, vout = 0, iout = 0, pout = 0, temp = 0, soc = 0, draw = 0;
float ah = 0, wh = 0;                  // delivered since last reset
int prot = 0, cc = 0;
bool outOn = false, skOk = false, charging = false, fanOn = false;
bool needApply = true;
int64_t epochOffset = 0;
bool ecoCpu = true;                    // true: 80 MHz, false: 240 MHz

// night schedule (times are minutes after midnight)
bool schedOn = false, overrideOff = false;
int dimAt = 0, offAt = 5 * 60, onAt = 17 * 60, tzMin = 0;
float nightV = 9.0;
int phase = 0;                         // 0 normal, 1 dimmed, 2 scheduled off

int localMinute() {                    // -1 until the clock is set
  if (!epochOffset) return -1;
  int64_t t = epochOffset + millis() / 1000 + tzMin * 60;
  return (t % 86400) / 60;
}
bool between(int t, int a, int b) { return a <= b ? (t >= a && t < b) : (t >= a || t < b); }
bool wantedOutput() { return want && !lowBatt && (phase != 2 || overrideOff); }

// history: 5 minutes (every 5 s) and 24 hours (every 5 min)
struct Point { float v, i, p; };
struct History {
  Point d[288]; int size, head, count;
  void add(Point x) { d[head] = x; head = (head + 1) % size; if (count < size) count++; }
};
History shortH = {{}, 60, 0, 0}, longH = {{}, 288, 0, 0};

// ---------- Modbus ----------
uint16_t crc16(const uint8_t* d, int n) {
  uint16_t c = 0xFFFF;
  while (n--) {
    c ^= *d++;
    for (int i = 0; i < 8; i++) c = (c & 1) ? (c >> 1) ^ 0xA001 : c >> 1;
  }
  return c;
}

bool transact(uint8_t* req, int len, uint8_t* res, int wantLen) {
  uint16_t c = crc16(req, len);
  req[len] = c & 0xFF; req[len + 1] = c >> 8;
  while (Serial2.available()) Serial2.read();
  Serial2.write(req, len + 2);
  if ((int)Serial2.readBytes(res, wantLen) != wantLen) return false;
  uint16_t rc = res[wantLen - 2] | (res[wantLen - 1] << 8);
  delay(5);
  return res[1] == req[1] && crc16(res, wantLen - 2) == rc;
}

bool writeReg(uint16_t reg, uint16_t val) {
  uint8_t q[8] = {1, 6, uint8_t(reg >> 8), uint8_t(reg), uint8_t(val >> 8), uint8_t(val)};
  uint8_t r[8];
  return transact(q, 6, r, 8);
}

bool readSK() {
  const int N = 19;                    // registers 0x00..0x12
  uint8_t q[8] = {1, 3, 0, 0, 0, N};
  uint8_t r[5 + 2 * N];
  if (!transact(q, 6, r, sizeof(r))) return false;
  auto reg = [&](int i) { return uint16_t(r[3 + 2 * i] << 8 | r[4 + 2 * i]); };
  vout = reg(2) / 100.0f;
  iout = reg(3) / 1000.0f;
  pout = reg(4) / 100.0f;
  float v = reg(5) / 100.0f;
  vbat = vbat < 1 ? v : vbat * 0.7f + v * 0.3f;   // smooth the reading
  temp = reg(13) / 10.0f;
  prot = reg(16);
  cc = reg(17);
  outOn = reg(18);
  return true;
}

// ---------- battery ----------
// Your rule: 12 V and up = full, 10-12 V = about half, under 10 V = 25% or less.
float socFromVolts(float v) {
  if (v >= 12) return 100;
  if (v >= 10) return 25 + (v - 10) / 2 * 35;
  return constrain((v - 7) / 3 * 25, 0.0f, 25.0f);
}

// ---------- control ----------
void save() {
  prefs.putFloat("vset", vset);  prefs.putFloat("iset", iset);
  prefs.putFloat("cut", cutV);   prefs.putFloat("back", backV);
  prefs.putFloat("fant", fanTemp);
  prefs.putBool("want", want);   prefs.putBool("low", lowBatt);
  prefs.putInt("fan", fanMode);    prefs.putBool("eco", ecoCpu);
  prefs.putBool("sched", schedOn); prefs.putFloat("nightv", nightV);
  prefs.putInt("dim", dimAt);      prefs.putInt("off", offAt);
  prefs.putInt("on", onAt);        prefs.putInt("tz", tzMin);
}

void applyOutput() {
  bool ok = writeReg(0x00, lroundf((phase == 1 ? nightV : vset) * 100)) &&
            writeReg(0x01, lroundf(iset * 1000)) &&
            writeReg(0x12, wantedOutput());
  needApply = !ok;
}

void runSchedule() {
  int t = localMinute(), p = 0;
  if (schedOn && t >= 0) {
    if (between(t, offAt, onAt)) p = 2;
    else if (between(t, dimAt, offAt)) p = 1;
  }
  if (p == phase) return;
  if (phase == 2 && p != 2 && schedOn) want = true;   // scheduled switch-on
  phase = p;
  overrideOff = false;
  needApply = true;
  save();
}

// Writes only on a change, so a tripped SK120 protection is not overridden.
void protectBattery() {
  static unsigned long lowSince = 0, okSince = 0;
  unsigned long now = millis();
  if (vbat < 5) return;
  if (vbat <= cutV) { if (!lowSince) lowSince = now; } else lowSince = 0;
  if (vbat >= backV) { if (!okSince) okSince = now; } else okSince = 0;
  if (!lowBatt && lowSince && now - lowSince > 30000) { lowBatt = true; needApply = true; save(); }
  if (lowBatt && okSince && now - okSince > 60000) { lowBatt = false; needApply = true; save(); }
  if (lowBatt && outOn) needApply = true;
}

void controlFan() {
  if (fanMode == 2) {
    if (!skOk || temp >= fanTemp) fanOn = true;   // unknown temperature: run it
    else if (temp <= fanTemp - 7) fanOn = false;
  } else fanOn = (fanMode == 1);
  digitalWrite(PIN_FAN, fanOn != RELAY_ACTIVE_LOW);
}

// ---------- log ----------
void writeLog() {
  File f = LittleFS.open("/log.csv", "a");
  if (!f) return;
  if (f.size() > 400000) {
    f.close();
    LittleFS.remove("/old.csv");
    LittleFS.rename("/log.csv", "/old.csv");
    f = LittleFS.open("/log.csv", "a");
  }
  if (f.size() == 0) f.println("time,uptime_s,battery_v,output_v,output_a,output_w,percent,output_on,charging,temp_c");
  uint32_t up = millis() / 1000;
  uint32_t t = epochOffset ? uint32_t(epochOffset + up) : 0;
  f.printf("%lu,%lu,%.2f,%.2f,%.3f,%.2f,%.0f,%d,%d,%.1f\n", (unsigned long)t,
           (unsigned long)up, vbat, vout, iout, pout, soc, outOn, charging, temp);
  f.close();
}

// ---------- web ----------
bool allowed() {
  if (server.authenticate(WEB_USER, WEB_PASS)) return true;
  server.requestAuthentication();
  return false;
}

void handleApi() {
  if (!allowed()) return;
  char j[760];
  snprintf(j, sizeof(j),
    "{\"vbat\":%.2f,\"vout\":%.2f,\"iout\":%.3f,\"pout\":%.2f,\"draw\":%.2f,"
    "\"temp\":%.1f,\"soc\":%.0f,\"ah\":%.3f,\"wh\":%.2f,\"prot\":%d,\"cc\":%d,"
    "\"on\":%d,\"sk\":%d,\"low\":%d,\"charging\":%d,\"fanOn\":%d,\"fan\":%d,"
    "\"vset\":%.2f,\"iset\":%.2f,\"cut\":%.2f,\"back\":%.2f,\"fant\":%.0f,"
    "\"lan\":%d,\"up\":%lu,\"sched\":%d,\"nightv\":%.1f,\"dim\":%d,"
    "\"off\":%d,\"onat\":%d,\"phase\":%d,\"now\":%d,\"eco\":%d}",
    vbat, vout, iout, pout, draw, temp, soc, ah, wh, prot, cc, outOn, skOk,
    lowBatt, charging, fanOn, fanMode, vset, iset, cutV, backV, fanTemp,
    WiFi.status() == WL_CONNECTED, millis() / 1000, schedOn, nightV, dimAt, offAt, onAt, phase, localMinute(), ecoCpu);
  server.send(200, "application/json", j);
}

void handleHistory() {
  if (!allowed()) return;
  History& h = server.arg("r") == "1" ? longH : shortH;
  String out = "[";
  out.reserve(h.count * 22 + 2);
  for (int k = 0; k < h.count; k++) {
    Point& x = h.d[(h.head - h.count + k + h.size) % h.size];
    char b[40];
    snprintf(b, sizeof(b), "%s[%.2f,%.2f,%.1f]", k ? "," : "", x.v, x.i, x.p);
    out += b;
  }
  out += "]";
  server.send(200, "application/json", out);
}

float argf(const char* n, float cur, float lo, float hi) {
  if (!server.hasArg(n) || server.arg(n).length() == 0) return cur;
  return constrain(server.arg(n).toFloat(), lo, hi);
}

void handleSet() {
  if (!allowed()) return;
  if (server.hasArg("time")) {
    epochOffset = (int64_t)server.arg("time").toInt() - millis() / 1000;
    if (server.hasArg("tz")) { tzMin = server.arg("tz").toInt(); save(); }
    server.send(204);
    return;
  }
  if (server.hasArg("want")) {
    want = server.arg("want").toInt();
    overrideOff = want && phase == 2;            // manual on during the off period
    needApply = true;
  }
  if (server.hasArg("eco")) { ecoCpu = server.arg("eco").toInt(); setCpuFrequencyMhz(ecoCpu ? 80 : 240); }
  if (server.hasArg("sched")) schedOn = server.arg("sched").toInt();
  if (server.hasArg("nightv")) needApply = true;
  nightV = argf("nightv", nightV, 7.0, 18.0);
  dimAt = argf("dim", dimAt, 0, 1439);
  offAt = argf("off", offAt, 0, 1439);
  onAt = argf("onat", onAt, 0, 1439);
  if (server.hasArg("vset") || server.hasArg("iset")) needApply = true;
  vset = argf("vset", vset, 7.0, 18.0);        // limits protect the lamps
  iset = argf("iset", iset, 0.5, 6.0);
  cutV = argf("cut", cutV, 7.0, 12.0);
  backV = argf("back", backV, cutV + 0.4, 13.0);
  fanTemp = argf("fant", fanTemp, 30, 70);
  if (server.hasArg("fan")) fanMode = constrain((int)server.arg("fan").toInt(), 0, 2);
  if (server.hasArg("reset")) { ah = 0; wh = 0; }
  if (server.hasArg("clear")) { LittleFS.remove("/log.csv"); LittleFS.remove("/old.csv"); }
  save();
  server.send(204);
}

void sendFile(const char* path) {
  if (!allowed()) return;
  File f = LittleFS.open(path, "r");
  if (!f) { server.send(404, "text/plain", "No log yet"); return; }
  server.sendHeader("Content-Disposition", "attachment");
  server.streamFile(f, "text/csv");
  f.close();
}

// ---------- network ----------
// Joins the house WiFi. If that fails, opens its own hotspot and keeps retrying.
void network() {
  static unsigned long lostAt = 0, lastTry = 0;
  static bool apOn = false, online = false;
  unsigned long now = millis();
  if (WiFi.status() == WL_CONNECTED) {
    lostAt = 0;
    if (!online) {
      online = true;
      Serial.print("Open http://"); Serial.println(WiFi.localIP());
      MDNS.begin("houselights");
      configTime(0, 0, "pool.ntp.org");
    }
    if (apOn) { WiFi.softAPdisconnect(true); apOn = false; }
    time_t t = time(nullptr);
    if (t > 1700000000) epochOffset = (int64_t)t - now / 1000;
    return;
  }
  if (online) { online = false; MDNS.end(); }
  if (!lostAt) lostAt = now;
  if (!apOn && now - lostAt > 15000) {
    WiFi.mode(WIFI_AP_STA);
    apOn = WiFi.softAP(AP_SSID, AP_PASS);
    Serial.println("Hotspot on: http://192.168.4.1");
  }
  if (now - lastTry > 60000) {
    lastTry = now;
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASS);
  }
}

// ---------- main ----------
void setup() {
  Serial.begin(115200);
  digitalWrite(PIN_FAN, RELAY_ACTIVE_LOW);
  pinMode(PIN_FAN, OUTPUT);
  Serial2.begin(115200, SERIAL_8N1, PIN_RX, PIN_TX);
  Serial2.setTimeout(150);
  LittleFS.begin(true);

  prefs.begin("lights3");
  vset = prefs.getFloat("vset", vset);  iset = prefs.getFloat("iset", iset);
  cutV = prefs.getFloat("cut", cutV);   backV = prefs.getFloat("back", backV);
  fanTemp = prefs.getFloat("fant", fanTemp);
  want = prefs.getBool("want", want);   lowBatt = prefs.getBool("low", lowBatt);
  fanMode = prefs.getInt("fan", fanMode);
  ecoCpu = prefs.getBool("eco", ecoCpu);
  setCpuFrequencyMhz(ecoCpu ? 80 : 240);
  schedOn = prefs.getBool("sched", schedOn); nightV = prefs.getFloat("nightv", nightV);
  dimAt = prefs.getInt("dim", dimAt);        offAt = prefs.getInt("off", offAt);
  onAt = prefs.getInt("on", onAt);           tzMin = prefs.getInt("tz", tzMin);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  server.on("/", [] { if (allowed()) server.send_P(200, "text/html", PAGE); });
  server.on("/api", handleApi);
  server.on("/history", handleHistory);
  server.on("/set", HTTP_POST, handleSet);
  server.on("/log.csv", [] { sendFile("/log.csv"); });
  server.on("/old.csv", [] { sendFile("/old.csv"); });
  server.begin();
}

void loop() {
  server.handleClient();
  network();
  static unsigned long last = 0, lastShort = 0, lastLong = 0, lastLog = 0;
  unsigned long now = millis();
  if (now - last < 1000) return;
  float dt = (now - last) / 1000.0f;
  last = now;
  runSchedule();

  skOk = readSK();
  if (skOk) {
    if (vbat >= 13.2f) charging = true;
    if (vbat < 13.0f) charging = false;
    soc = socFromVolts(vbat);
    draw = vbat > 5 ? pout / (0.88f * vbat) : 0;   // estimated current into SK120
    ah += iout * dt / 3600;
    wh += pout * dt / 3600;
    protectBattery();
    if (needApply) applyOutput();
    if (now - lastShort >= 5000) { lastShort = now; shortH.add({vbat, iout, pout}); }
    if (now - lastLong >= 300000) { lastLong = now; longH.add({vbat, iout, pout}); }
    if (now - lastLog >= 60000) { lastLog = now; writeLog(); }
  }
  controlFan();
}

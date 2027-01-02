#include <Arduino.h>
#include <ArduinoOTA.h>
#include <EEPROM.h>
#include <ESP8266HTTPUpdateServer.h>
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include "web_ui.h"

// ============================================================
//  Phicomm S7 Body Fat Scale — ESP8266 Replacement Firmware
//  v1.1.0 — Multi-User Auto-Recognition & Modern Responsive Web UI
//
//  Features: Weight / Impedance / Body Fat / Water / BMI /
//            Fat-Free Mass / BMR / Muscle / Bone Mass / Multi-User
//  Hardware: CS1258 BIA AFE + MCU UART + Heater + Web UI
//  License:  MIT
// ============================================================
#define FW_VERSION "1.1.1"

#if __has_include("config.h")
#include "config.h"
#endif

#ifndef S7_DEVICE_ID
#define S7_DEVICE_ID "phicomm_s7"
#endif
#ifndef S7_DEVICE_NAME
#define S7_DEVICE_NAME "Phicomm S7"
#endif

static constexpr uint8_t PIN_CS  = 16;
static constexpr uint8_t PIN_CLK = 14;
static constexpr uint8_t PIN_DIO = 12;

static constexpr uint32_t EEPROM_MAGIC      = 0x53375632; // S7V2 (multi-user)
static constexpr uint8_t  MAX_USERS         = 8;
static constexpr uint8_t  HIST_MAX          = 12;
static constexpr uint16_t DEFAULT_CAL_OFFSET = 1100;
static constexpr uint32_t MQTT_RECONNECT_MS  = 5000;
static constexpr uint32_t WIFI_RETRY_MS      = 10000;
static constexpr uint8_t  UART_MAX_FRAME     = 40;
static constexpr uint32_t MCU_TIMEOUT_MS     = 5000;
static constexpr float    WEIGHT_ON_THRESH   = 3.0f;
static constexpr uint32_t IMPEDANCE_COOL_MS  = 5000;
static constexpr float    WEIGHT_STABLE_DELTA= 0.3f;   // kg — weight change threshold
static constexpr uint32_t WEIGHT_STABLE_MS   = 3000;   // ms — how long weight must be stable

WiFiClient   wifiClient;
PubSubClient mqtt(wifiClient);
ESP8266WebServer  web(80);
ESP8266HTTPUpdateServer httpUpdater;

struct UserProfile {
  uint8_t enabled;
  char    name[20];
  uint8_t male;
  uint8_t age;
  float   heightM;
  float   lastWeight;
};

struct HistEntry {
  char  user[20];
  float weightKg;
  float fatPct;
  float bmi;
};

struct Config {
  uint32_t magic;
  char     ssid[33];
  char     pass[65];
  char     mqttHost[65];
  uint16_t mqttPort;
  char     mqttUser[33];
  char     mqttPass[65];
  char     otaPass[33];
  uint8_t  male;
  uint8_t  age;
  float    heightM;
  uint32_t mcuBaud;
  uint8_t  weightHi;
  uint8_t  weightLo;
  float    weightDiv;
  float    weightOffset;
  float    zScale;
  float    zOffset;
  int8_t   heaterPin;
  uint8_t  heaterHigh;
  uint16_t heaterMaxSec;
  // Multi-user fields
  uint8_t     activeUser;
  uint8_t     autoIdentify;
  float       matchTolKg;
  UserProfile users[MAX_USERS];
};

struct McuFrame { uint8_t buf[UART_MAX_FRAME]; uint8_t pos, expected; bool synced; };
struct ChResult { uint32_t raw; uint16_t ohm; };

struct Meas {
  bool     mcuAlive;
  uint32_t lastFrameMs;
  uint8_t  lastCmd10[UART_MAX_FRAME];
  uint8_t  lastCmd10Len;
  uint16_t weightRaw;
  float    weightKg;
  bool     csOk;
  uint8_t  csInitAttempts;
  char     csLog[600];
  uint32_t shortAdc, calA, calB;
  ChResult lrLeg, rlLeg, lrHand, rLeg, lLeg;
  ChResult lhLl, lhRl, rhLl, rhRl;
  uint16_t bodyRes, z1, z2, z3, z4, z5;
  bool     bodyValid;
  float    zEffOhm;
  float    bmi, ffmKg, fatPct, waterPct, bmr;
  float    musKg, musPct, boneKg;
  uint32_t lastImpedMs, lastScanDurMs;
  bool     userMatched;
  char     matchedName[20];
};

static HistEntry histBuf[HIST_MAX];
static uint8_t   histCount = 0;

Config cfg; Meas m; McuFrame rx;
uint32_t lastMqttMs, lastWifiMs, heaterOffMs;
bool heaterOn, apOn, otaOn;
static bool     wifiReconnectPending = false;
static uint32_t wifiReconnectAt     = 0;

// Weight debounce state
static bool     personOnScale    = false;
static bool     measurementDone  = false;
static float    stableWeight     = 0;
static uint32_t weightStableSince= 0;

static void cpStr(char *d, size_t n, const char *s) { snprintf(d, n, "%s", s ? s : ""); }

static String topicBase() { return String("s7/") + S7_DEVICE_ID; }

static String hexDump(const uint8_t *d, uint8_t len) {
  String s; s.reserve(len * 3);
  for (uint8_t i = 0; i < len; i++) { if (i) s += ' '; char h[4]; snprintf(h, sizeof(h), "%02X", d[i]); s += h; }
  return s;
}

// ============================================================
//  CS1258 bit-bang driver
// ============================================================
static void csDelay(uint16_t us) { delayMicroseconds(us); }

static void csBegin() {
  digitalWrite(PIN_CLK, LOW); csDelay(800);
  digitalWrite(PIN_CS, LOW);  csDelay(2);
}
static void csEnd() {
  digitalWrite(PIN_CS, HIGH); csDelay(2);
  digitalWrite(PIN_CLK, HIGH);
  pinMode(PIN_DIO, INPUT);    delay(2);
}

static void csWriteByte(uint8_t v) {
  pinMode(PIN_DIO, OUTPUT);
  for (uint8_t i = 0; i < 8; i++) {
    digitalWrite(PIN_DIO, (v & 0x80) ? HIGH : LOW);
    csDelay(1); digitalWrite(PIN_CLK, HIGH);
    csDelay(1); digitalWrite(PIN_CLK, LOW);
    v <<= 1; csDelay(1);
  }
  csDelay(2);
}

static uint8_t csReadByte() {
  uint8_t v = 0; pinMode(PIN_DIO, INPUT);
  for (uint8_t i = 0; i < 8; i++) {
    digitalWrite(PIN_CLK, HIGH); v <<= 1; csDelay(1);
    digitalWrite(PIN_CLK, LOW);
    if (digitalRead(PIN_DIO)) v |= 1;
    csDelay(1);
  }
  return v;
}

static void csWriteReg(uint8_t reg, uint8_t val) {
  csBegin(); csWriteByte(0x80 | reg); csDelay(2);
  csWriteByte(val); csEnd();
}

static uint8_t csReadReg(uint8_t reg) {
  csBegin(); csWriteByte(reg);
  uint8_t v = csReadByte(); csEnd(); return v;
}

static bool csWriteVerify(uint8_t reg, uint8_t val, uint8_t retries = 2) {
  for (uint8_t i = 0; i < retries; i++) {
    csWriteReg(reg, val); delay(1);
    if (csReadReg(reg) == val) return true;
    delay(1);
  }
  return false;
}

static uint32_t csReadAdc24() {
  csBegin(); csWriteByte(0x09); csDelay(2);
  uint8_t b0 = csReadByte(), b1 = csReadByte(), b2 = csReadByte();
  csEnd();
  return ((uint32_t)(b0 ^ 0x80) << 16) | ((uint32_t)b1 << 8) | b2;
}

static void csReadAdc24Raw(uint8_t *b0, uint8_t *b1, uint8_t *b2) {
  csBegin(); csWriteByte(0x09); csDelay(2);
  *b0 = csReadByte(); *b1 = csReadByte(); *b2 = csReadByte();
  csEnd();
}

static uint32_t csSampleAvg(uint8_t n, uint16_t jump) {
  uint32_t sum = 0, prev = 0;
  uint8_t acc = 0, kept = 0;
  for (uint8_t t = 0; t < 110 && acc < n; t++) {
    delay(3); uint32_t r = csReadAdc24();
    if (acc > 0) {
      uint32_t d = r > prev ? r - prev : prev - r;
      if (d > jump) { prev = r; continue; }
    }
    prev = r; acc++;
    if (acc > 4) { sum += r; kept++; }
    yield();
  }
  return kept ? sum / kept : prev;
}

static bool csResetInit() {
  char *L = m.csLog; int P = 0;
  #define LOG(fmt, ...) P += snprintf(L+P, sizeof(m.csLog)-P, fmt, ##__VA_ARGS__)

  pinMode(PIN_CS, OUTPUT); pinMode(PIN_CLK, OUTPUT); pinMode(PIN_DIO, INPUT);
  digitalWrite(PIN_CS, HIGH); digitalWrite(PIN_CLK, HIGH);
  delay(100);

  csWriteReg(0xEA, 0x96);
  delay(10);
  uint8_t r0A = csReadReg(0x0A);
  LOG("r0A=%02X ", r0A);
  if (!(r0A & 0x40)) { LOG("FAIL:r0A"); return false; }

  if (!csWriteVerify(0x59, 0x6A)) { LOG("FAIL:59"); return false; }
  LOG("59=6A ");

  uint8_t r12 = csReadReg(0x12);
  uint8_t r13 = csReadReg(0x13);
  LOG("r12=%02X r13=%02X ", r12, r13);

  struct { uint8_t reg; uint8_t val; } steps[] = {
    {0x59, 0xA6}, {0x5A, 0x5A}, {0x12, r13}, {0x13, r13}, {0x10, 0xBF}
  };
  for (auto &s : steps) {
    if (!csWriteVerify(s.reg, s.val)) {
      LOG("FAIL:%02X", s.reg);
      return false;
    }
  }
  LOG("init=OK");
  #undef LOG
  return true;
}

static bool csPreBaseline() {
  char *L = m.csLog; int P = strlen(L);
  #define LOG(fmt, ...) P += snprintf(L+P, sizeof(m.csLog)-P, fmt, ##__VA_ARGS__)

  if (!csWriteVerify(0x05, 0x42)) { LOG(" FAIL:05"); return false; }
  csWriteReg(0x00, 0xCA);
  delay(20);
  if (!csWriteVerify(0x02, 0x4E)) { LOG(" FAIL:02"); return false; }
  LOG(" pre=OK");
  #undef LOG
  return true;
}

static uint32_t csReadBaseline(uint8_t reg8val, char *L, int *P) {
  csWriteReg(0x08, reg8val);
  delay(2);
  csWriteReg(0x07, 0x00);
  delay(2);
  csWriteReg(0x00, 0xCF);
  delay(5);

  uint8_t db0, db1, db2;
  csReadAdc24Raw(&db0, &db1, &db2);
  *P += snprintf(L + *P, 600 - *P, "\n  bl_%02X: 1st=%02X%02X%02X",
    reg8val, db0, db1, db2);

  delay(5);
  csReadAdc24Raw(&db0, &db1, &db2);
  *P += snprintf(L + *P, 600 - *P, " 2nd=%02X%02X%02X", db0, db1, db2);

  uint32_t v = csSampleAvg(8, 500);
  *P += snprintf(L + *P, 600 - *P, " avg=%lu", (unsigned long)v);

  csWriteReg(0x00, 0xCA);
  delay(2);
  return v;
}

static uint16_t adcToOhm(uint32_t raw, uint32_t shortA, uint32_t calA, uint32_t calB) {
  int32_t span = (int32_t)(calB - calA) - (int32_t)DEFAULT_CAL_OFFSET;
  if (span > 100) {
    if (raw <= shortA) return 0;
    float z = (float)(raw - shortA) * 7000.0f / (float)span;
    if (z < 0) return 0;
    if (z > 65535) return 65535;
    return (uint16_t)z;
  }
  // Fallback: CS1258 baseline calibration modes return zero on this chip.
  // Direct mapping from ADC delta to ohms.
  static const uint32_t ADC_ZERO = 8388608;
  if (raw <= ADC_ZERO) return 0;
  uint32_t delta = raw - ADC_ZERO;
  uint32_t ohm = delta / 512;
  if (ohm > 65535) return 65535;
  return (uint16_t)ohm;
}

static ChResult csReadChannel(uint8_t ch) {
  ChResult r = {0, 0};
  csWriteVerify(0x08, 0x03);
  csWriteVerify(0x07, ch);
  csWriteReg(0x00, 0xCF);
  delay(1);
  r.raw = csSampleAvg(20, 1000);
  r.ohm = adcToOhm(r.raw, m.shortAdc, m.calA, m.calB);
  csWriteReg(0x00, 0xCA);
  delay(2);
  return r;
}

static uint16_t half2(uint16_t a, uint16_t b) { return (uint16_t)(((uint32_t)a + b) / 2); }
static uint16_t halfS(int32_t v) { return v <= 0 ? 0 : (v > 131070 ? 65535 : (uint16_t)(v / 2)); }

static void csDoImpedanceScan() {
  uint32_t t0 = millis();
  memset(m.csLog, 0, sizeof(m.csLog));
  m.csInitAttempts++;

  m.csOk = csResetInit();
  if (!m.csOk) { m.lastScanDurMs = millis()-t0; m.lastImpedMs = millis(); return; }

  if (!csPreBaseline()) {
    m.csOk = false;
    m.lastScanDurMs = millis()-t0; m.lastImpedMs = millis(); return;
  }

  int lpos = strlen(m.csLog);
  lpos += snprintf(m.csLog+lpos, sizeof(m.csLog)-lpos, "\n--- baselines ---");

  m.shortAdc = csReadBaseline(0x33, m.csLog, &lpos);
  m.calA     = csReadBaseline(0x13, m.csLog, &lpos);
  m.calB     = csReadBaseline(0x23, m.csLog, &lpos);

  lpos += snprintf(m.csLog+lpos, sizeof(m.csLog)-lpos,
    "\nspan=%ld", (long)((int32_t)(m.calB-m.calA)-(int32_t)DEFAULT_CAL_OFFSET));

  m.lrLeg  = csReadChannel(0xEB); m.rlLeg  = csReadChannel(0xBE);
  m.lrHand = csReadChannel(0x14); m.rLeg   = csReadChannel(0xDB);
  m.lLeg   = csReadChannel(0x8E); m.lhLl   = csReadChannel(0x3C);
  m.lhRl   = csReadChannel(0x28); m.rhLl   = csReadChannel(0x7D);
  m.rhRl   = csReadChannel(0x69);

  m.bodyRes = half2(m.rlLeg.ohm, m.lrLeg.ohm);
  m.z1 = halfS((int32_t)m.lrHand.ohm + m.lhRl.ohm - m.rhRl.ohm);
  m.z2 = halfS((int32_t)m.rhRl.ohm   + m.lrHand.ohm - m.lhRl.ohm);
  m.z3 = halfS((int32_t)m.rhLl.ohm   - m.rhRl.ohm + m.bodyRes);
  m.z4 = halfS((int32_t)m.rhRl.ohm   - m.rhLl.ohm + m.bodyRes);
  m.z5 = (uint16_t)(((uint32_t)m.rhLl.ohm + m.lhRl.ohm) / 50);

  m.bodyValid = m.bodyRes >= 50 && m.bodyRes <= 3000;
  m.zEffOhm = m.bodyValid ? m.bodyRes * cfg.zScale + cfg.zOffset : 0;
  m.lastImpedMs = millis();
  m.lastScanDurMs = millis() - t0;
}

static void calcBodyComp() {
  float w = (stableWeight >= WEIGHT_ON_THRESH) ? stableWeight : m.weightKg;
  float h = cfg.heightM, hCm = h*100, z = m.zEffOhm;
  float age = (float)cfg.age;
  bool male = cfg.male;
  if (w <= 0 || h <= 0) return;
  m.bmi = w / (h * h);
  if (z <= 0) return;

  // LBM (bodymiscale / Xiaomi)
  float lbm = (hCm * 9.058f / 100.0f) * (hCm / 100.0f)
            + w * 0.32f + 12.226f - z * 0.0068f - age * 0.0542f;
  if (lbm > w * 0.98f) lbm = w * 0.98f;
  if (lbm < 0) lbm = 0;
  m.ffmKg = lbm;

  // Fat% (Xiaomi / Zepp Life)
  float adjust, coeff;
  if (male) {
    adjust = 0.8f;
    coeff = (w < 61.0f) ? 0.98f : 1.0f;
  } else {
    adjust = (age <= 49.0f) ? 9.25f : 7.25f;
    coeff = 1.0f;
    if (w > 60.0f) coeff = 0.96f * ((hCm > 160.0f) ? 1.03f : 1.0f);
    else if (w < 50.0f) coeff = 1.02f * ((hCm > 160.0f) ? 1.03f : 1.0f);
  }
  m.fatPct = (1.0f - ((lbm - adjust) * coeff / w)) * 100.0f;
  if (m.fatPct < 5) m.fatPct = 5;
  if (m.fatPct > 75) m.fatPct = 75;

  // Water%
  m.waterPct = (100.0f - m.fatPct) * 0.7f;
  m.waterPct *= (m.waterPct <= 50.0f) ? 1.02f : 0.98f;
  if (m.waterPct < 35) m.waterPct = 35;
  if (m.waterPct > 75) m.waterPct = 75;

  // BMR (Katch-McArdle)
  m.bmr = 370.0f + 21.6f * lbm;

  // Bone mass (bodymiscale)
  float base = male ? 0.18016894f : 0.245691014f;
  m.boneKg = -1.0f * (base - lbm * 0.05158f);
  m.boneKg += (m.boneKg > 2.2f) ? 0.1f : -0.1f;
  if (m.boneKg < 0.5f) m.boneKg = 0.5f;
  if (m.boneKg > 8.0f) m.boneKg = 8.0f;

  // Muscle mass
  m.musKg = w - (m.fatPct * 0.01f * w) - m.boneKg;
  if (m.musKg < 10) m.musKg = 10;
  m.musPct = m.musKg / w * 100.0f;
}

// ============================================================
//  MCU UART
// ============================================================
static uint8_t xorCheck(const uint8_t *d, uint8_t n) { uint8_t x=0; for(uint8_t i=0;i<n;i++) x^=d[i]; return x; }
static void mcuSend(const uint8_t *d, uint8_t len) { Serial.write(d, len); }

static void mcuSendStatus10() {
  uint8_t f[7]={0xC6,0x04,0x10,0,0,0,0};
  f[3]=m.csOk?1:0;
  f[4]=(WiFi.status()==WL_CONNECTED)?1:0;
  f[5]=mqtt.connected()?1:0;
  f[6]=xorCheck(f,6); mcuSend(f,7);
}

static void handleCmd10(const uint8_t *frame, uint8_t total) {
  uint8_t payLen = frame[1] > 1 ? frame[1] - 1 : 0;
  m.lastCmd10Len = total;
  memcpy(m.lastCmd10, frame, total < UART_MAX_FRAME ? total : UART_MAX_FRAME);
  if (cfg.weightHi < payLen && cfg.weightLo < payLen) {
    m.weightRaw = ((uint16_t)frame[3+cfg.weightHi]<<8) | (uint16_t)frame[3+cfg.weightLo];
    m.weightKg = (float)m.weightRaw / cfg.weightDiv + cfg.weightOffset;
    if (m.weightKg < 0) m.weightKg = 0;
  }
  mcuSendStatus10();
}

static void handleGenericC5(uint8_t cmd) {
  uint8_t f[5]={0xC6,0x02,cmd,0x00,0}; f[4]=xorCheck(f,4); mcuSend(f,5);
}

static void dispatchFrame(const uint8_t *fr, uint8_t total) {
  m.mcuAlive = true; m.lastFrameMs = millis();
  if (fr[0]==0xC5) { if (fr[2]==0x10) handleCmd10(fr,total); else handleGenericC5(fr[2]); }
}

static void uartPoll() {
  while (Serial.available()) {
    uint8_t b = Serial.read();
    if (!rx.synced) { if (b==0xC5||b==0xC6) { rx.buf[0]=b; rx.pos=1; rx.expected=0; rx.synced=true; } continue; }
    rx.buf[rx.pos++] = b;
    if (rx.pos==2) { rx.expected=b+3; if (rx.expected>UART_MAX_FRAME||rx.expected<4) { rx.synced=false; continue; } }
    if (rx.pos>=rx.expected && rx.expected>=4) {
      if (xorCheck(rx.buf,rx.expected-1)==rx.buf[rx.expected-1]) dispatchFrame(rx.buf,rx.expected);
      rx.synced=false;
    }
    if (rx.pos>=UART_MAX_FRAME) rx.synced=false;
  }
  if (m.mcuAlive && millis()-m.lastFrameMs > MCU_TIMEOUT_MS) m.mcuAlive=false;
}

// ============================================================
//  Config
// ============================================================
static String jsonEsc(const char *s) {
  String o; if (!s) return o;
  for (const char *p = s; *p; p++) {
    unsigned char c = (unsigned char)*p;
    if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
    else if (c >= 0x20) o += (char)c;
  }
  return o;
}

static void syncActiveUserFields() {
  if (cfg.activeUser >= MAX_USERS || !cfg.users[cfg.activeUser].enabled) {
    cfg.activeUser = 0;
    for (uint8_t i = 0; i < MAX_USERS; i++) {
      if (cfg.users[i].enabled) { cfg.activeUser = i; break; }
    }
  }
  UserProfile &u = cfg.users[cfg.activeUser];
  cfg.male = u.male;
  cfg.age = u.age;
  cfg.heightM = u.heightM;
  if (!m.matchedName[0]) cpStr(m.matchedName, sizeof(m.matchedName), u.name);
}

static void identifyUser(float w) {
  if (!cfg.autoIdentify) {
    syncActiveUserFields();
    m.userMatched = true;
    cpStr(m.matchedName, sizeof(m.matchedName), cfg.users[cfg.activeUser].name);
    return;
  }
  int8_t bestIdx = -1;
  float bestDiff = 9999.0f;
  bool anyHasWeight = false;
  for (uint8_t i = 0; i < MAX_USERS; i++) {
    if (!cfg.users[i].enabled) continue;
    if (cfg.users[i].lastWeight > 1.0f) {
      anyHasWeight = true;
      float d = fabsf(w - cfg.users[i].lastWeight);
      if (d <= cfg.matchTolKg && d < bestDiff) {
        bestDiff = d;
        bestIdx = (int8_t)i;
      }
    }
  }
  if (bestIdx >= 0) {
    cfg.activeUser = (uint8_t)bestIdx;
    syncActiveUserFields();
    m.userMatched = true;
    cpStr(m.matchedName, sizeof(m.matchedName), cfg.users[bestIdx].name);
  } else if (!anyHasWeight) {
    syncActiveUserFields();
    m.userMatched = true;
    cpStr(m.matchedName, sizeof(m.matchedName), cfg.users[cfg.activeUser].name);
  } else {
    syncActiveUserFields();
    m.userMatched = false;
    cpStr(m.matchedName, sizeof(m.matchedName), "\xe8\xae\xbf\xe5\xae\xa2"); // 访客
  }
}

static void pushHistory(float w) {
  if (histCount >= HIST_MAX) {
    memmove(&histBuf[1], &histBuf[0], sizeof(HistEntry) * (HIST_MAX - 1));
  } else {
    if (histCount > 0) memmove(&histBuf[1], &histBuf[0], sizeof(HistEntry) * histCount);
    histCount++;
  }
  cpStr(histBuf[0].user, sizeof(histBuf[0].user), m.matchedName[0] ? m.matchedName : cfg.users[cfg.activeUser].name);
  histBuf[0].weightKg = w;
  histBuf[0].fatPct = m.fatPct;
  histBuf[0].bmi = m.bmi;
}

static void saveConfig() { EEPROM.put(0, cfg); EEPROM.commit(); }
static void loadConfig() {
  EEPROM.begin(1024); EEPROM.get(0, cfg);
  if (cfg.magic != EEPROM_MAGIC) {
    memset(&cfg, 0, sizeof(cfg)); cfg.magic = EEPROM_MAGIC;
    cfg.mqttPort = 1883;
    cfg.male = 1; cfg.age = 28; cfg.heightM = 1.75f;
    cfg.mcuBaud = 115200; cfg.weightHi = 0; cfg.weightLo = 1;
    cfg.weightDiv = 100; cfg.weightOffset = 0;
    cfg.zScale = 1; cfg.zOffset = 0;
    cfg.heaterPin = 13; cfg.heaterHigh = 1; cfg.heaterMaxSec = 60;
    cfg.activeUser = 0;
    cfg.autoIdentify = 1;
    cfg.matchTolKg = 5.0f;
    cfg.users[0].enabled = 1;
    cpStr(cfg.users[0].name, sizeof(cfg.users[0].name), "\xe9\xbb\x98\xe8\xae\xa4\xe7\x94\xa8\xe6\x88\xb7"); // 默认用户
    cfg.users[0].male = 1;
    cfg.users[0].age = 28;
    cfg.users[0].heightM = 1.75f;
    cfg.users[0].lastWeight = 0.0f;
    saveConfig();
  }
  if (cfg.matchTolKg < 1.0f || cfg.matchTolKg > 20.0f) cfg.matchTolKg = 5.0f;
  syncActiveUserFields();
}
static void heaterSet(bool on) {
  if (cfg.heaterPin>=0&&cfg.heaterPin<=16) {
    pinMode((uint8_t)cfg.heaterPin,OUTPUT);
    digitalWrite((uint8_t)cfg.heaterPin,(on==(cfg.heaterHigh!=0))?HIGH:LOW);
    heaterOn=on; heaterOffMs=on?millis()+(uint32_t)cfg.heaterMaxSec*1000UL:0;
  } else { heaterOn=false; heaterOffMs=0; }
}

// ============================================================
//  MQTT
// ============================================================
static String stateJson(bool webExtra = false) {
  float wt = m.weightKg;
  if (wt < WEIGHT_ON_THRESH && stableWeight >= WEIGHT_ON_THRESH)
    wt = stableWeight;
  const char *uname = m.matchedName[0] ? m.matchedName : cfg.users[cfg.activeUser].name;
  String uEsc = jsonEsc(uname);
  char buf[1600];
  snprintf(buf, sizeof(buf),
    "{\"weight_kg\":%.2f,\"weight_raw\":%u,"
    "\"mcu_alive\":%u,\"impedance_ohm\":%.1f,"
    "\"body_fat_percent\":%.1f,\"water_percent\":%.1f,"
    "\"bmi\":%.1f,\"fat_free_mass_kg\":%.2f,"
    "\"bmr_kcal\":%.0f,\"skeletal_muscle_percent\":%.1f,"
    "\"bone_mass_kg\":%.2f,\"body_res_ohm\":%u,"
    "\"cs_ok\":%u,\"scan_ms\":%lu,\"body_valid\":%u,\"heater\":%u,\"rssi\":%d,"
    "\"age\":%u,\"height_m\":%.2f,\"sex\":\"%s\","
    "\"user_name\":\"%s\",\"user_index\":%u,\"user_matched\":%u,\"auto_identify\":%u",
    wt, m.weightRaw, m.mcuAlive?1:0, m.zEffOhm,
    m.fatPct, m.waterPct, m.bmi, m.ffmKg, m.bmr, m.musPct,
    m.boneKg, m.bodyRes, m.csOk?1:0,
    (unsigned long)m.lastScanDurMs, m.bodyValid?1:0, heaterOn?1:0,
    WiFi.status()==WL_CONNECTED?WiFi.RSSI():0,
    cfg.age, cfg.heightM,
    cfg.male ? "\xe7\x94\xb7" : "\xe5\xa5\xb3",
    uEsc.c_str(), cfg.activeUser, m.userMatched?1:0, cfg.autoIdentify?1:0);
  String out(buf);
  if (webExtra) {
    out += ",\"version\":\"" FW_VERSION "\",\"wifi_ok\":";
    out += (WiFi.status()==WL_CONNECTED ? "1" : "0");
    out += ",\"mqtt_ok\":"; out += (mqtt.connected() ? "1" : "0");
    out += ",\"ip\":\""; out += (WiFi.status()==WL_CONNECTED ? WiFi.localIP().toString() : WiFi.softAPIP().toString());
    out += "\",\"free_heap\":"; out += String(ESP.getFreeHeap());
    out += ",\"measuring\":"; out += ((personOnScale && !measurementDone) ? "1" : "0");
    out += ",\"history\":[";
    for (uint8_t i = 0; i < histCount; i++) {
      if (i) out += ',';
      char hb[96];
      snprintf(hb, sizeof(hb), "{\"u\":\"%s\",\"w\":%.2f,\"f\":%.1f,\"b\":%.1f}",
        jsonEsc(histBuf[i].user).c_str(), histBuf[i].weightKg, histBuf[i].fatPct, histBuf[i].bmi);
      out += hb;
    }
    out += "]";
  }
  out += "}";
  return out;
}

static void pubEntity(const char *domain, const char *key, const char *json) {
  String t = String("homeassistant/") + domain + "/" + S7_DEVICE_ID + "/" + key + "/config";
  mqtt.publish(t.c_str(), json, true);
  yield();
}

static void pubDiscovery() {
  String base = topicBase();
  String state = base + "/state";
  char p[700];

  // Shared device block
  const char *dev =
    ",\"device\":{\"identifiers\":[\"" S7_DEVICE_ID "\"],"
    "\"name\":\"" S7_DEVICE_NAME "\",\"manufacturer\":\"Phicomm\",\"model\":\"S7\","
    "\"sw_version\":\"" FW_VERSION "\"}";

  // --- Sensors ---
  struct SD { const char *key, *name, *unit, *dc, *tpl, *ic; };
  SD sensors[] = {
    {"weight_kg",       "\xe4\xbd\x93\xe9\x87\x8d",  "kg",   "weight",          "weight_kg",               "mdi:scale-bathroom"},
    {"bmi",             "BMI",     "",     "",                "bmi",                     "mdi:human"},
    {"body_fat_percent","\xe4\xbd\x93\xe8\x84\x82\xe7\x8e\x87","%",    "",                "body_fat_percent",        "mdi:percent"},
    {"water_percent",   "\xe6\xb0\xb4\xe5\x88\x86\xe7\x8e\x87",   "%",    "",                "water_percent",           "mdi:water-percent"},
    {"impedance_ohm",   "\xe9\x98\xbb\xe6\x8a\x97","\xce\xa9","",          "impedance_ohm",           "mdi:flash-triangle"},
    {"fat_free_mass_kg","\xe5\x8e\xbb\xe8\x84\x82\xe4\xbd\x93\xe9\x87\x8d","kg","",             "fat_free_mass_kg",        "mdi:arm-flex"},
    {"bmr_kcal",        "\xe5\x9f\xba\xe7\xa1\x80\xe4\xbb\xa3\xe8\xb0\xa2",     "kcal", "",                "bmr_kcal",                "mdi:fire"},
    {"skeletal_muscle_percent","\xe8\x82\x8c\xe8\x82\x89\xe7\x8e\x87","%","",              "skeletal_muscle_percent", "mdi:arm-flex-outline"},
    {"bone_mass_kg",    "\xe9\xaa\xa8\xe9\x87\x8f","kg",  "",                "bone_mass_kg",            "mdi:bone"},
    {"rssi",            "WiFi RSSI","dBm", "signal_strength","rssi",                    "mdi:wifi"},
  };

  for (auto &s : sensors) {
    snprintf(p, sizeof(p),
      "{\"name\":\"%s\",\"unique_id\":\"%s_%s\","
      "\"state_topic\":\"%s\","
      "\"value_template\":\"{{ value_json.%s }}\"",
      s.name, S7_DEVICE_ID, s.key,
      state.c_str(), s.tpl);
    String ps(p);
    if (s.unit[0]) { ps += ",\"unit_of_measurement\":\""; ps += s.unit; ps += "\""; }
    if (s.dc[0])   { ps += ",\"device_class\":\""; ps += s.dc; ps += "\""; }
    ps += ",\"state_class\":\"measurement\"";
    ps += ",\"icon\":\""; ps += s.ic; ps += "\"";
    ps += dev;
    ps += "}";
    pubEntity("sensor", s.key, ps.c_str());
  }

  // --- Binary sensors ---
  snprintf(p, sizeof(p),
    "{\"name\":\"MCU \xe5\x9c\xa8\xe7\xba\xbf\",\"unique_id\":\"%s_mcu_alive\","
    "\"state_topic\":\"%s\","
    "\"value_template\":\"{{ 'ON' if value_json.mcu_alive else 'OFF' }}\","
    "\"device_class\":\"connectivity\",\"icon\":\"mdi:chip\""
    "%s}",
    S7_DEVICE_ID, state.c_str(), dev);
  pubEntity("binary_sensor", "mcu_alive", p);

  snprintf(p, sizeof(p),
    "{\"name\":\"CS1258\",\"unique_id\":\"%s_cs_ok\","
    "\"state_topic\":\"%s\","
    "\"value_template\":\"{{ 'ON' if value_json.cs_ok else 'OFF' }}\","
    "\"device_class\":\"connectivity\",\"icon\":\"mdi:integrated-circuit-chip\""
    "%s}",
    S7_DEVICE_ID, state.c_str(), dev);
  pubEntity("binary_sensor", "cs_ok", p);

  // --- Switch: heater ---
  snprintf(p, sizeof(p),
    "{\"name\":\"\xe5\x8a\xa0\xe7\x83\xad\xe5\x99\xa8\",\"unique_id\":\"%s_heater\","
    "\"state_topic\":\"%s\","
    "\"command_topic\":\"%s/cmd/heater\","
    "\"value_template\":\"{{ 'ON' if value_json.heater else 'OFF' }}\","
    "\"payload_on\":\"ON\",\"payload_off\":\"OFF\","
    "\"icon\":\"mdi:radiator\""
    "%s}",
    S7_DEVICE_ID, state.c_str(), base.c_str(), dev);
  pubEntity("switch", "heater", p);

  // --- Button: scan impedance ---
  snprintf(p, sizeof(p),
    "{\"name\":\"\xe6\xb5\x8b\xe9\x87\x8f\xe9\x98\xbb\xe6\x8a\x97\",\"unique_id\":\"%s_scan_impedance\","
    "\"command_topic\":\"%s/cmd/impedance\","
    "\"payload_press\":\"1\","
    "\"icon\":\"mdi:flash-triangle-outline\""
    "%s}",
    S7_DEVICE_ID, base.c_str(), dev);
  pubEntity("button", "scan_impedance", p);

  // --- Number: age (box mode, not slider) ---
  snprintf(p, sizeof(p),
    "{\"name\":\"\xe5\xb9\xb4\xe9\xbe\x84\",\"unique_id\":\"%s_age\","
    "\"state_topic\":\"%s\","
    "\"command_topic\":\"%s/cmd/age\","
    "\"value_template\":\"{{ value_json.age }}\","
    "\"min\":10,\"max\":99,\"step\":1,\"mode\":\"box\","
    "\"icon\":\"mdi:calendar-account\""
    "%s}",
    S7_DEVICE_ID, state.c_str(), base.c_str(), dev);
  pubEntity("number", "age", p);

  // --- Number: height (box mode, cm) ---
  snprintf(p, sizeof(p),
    "{\"name\":\"\xe8\xba\xab\xe9\xab\x98\",\"unique_id\":\"%s_height\","
    "\"state_topic\":\"%s\","
    "\"command_topic\":\"%s/cmd/height\","
    "\"value_template\":\"{{ (value_json.height_m * 100) | round(0) }}\","
    "\"min\":100,\"max\":250,\"step\":1,\"mode\":\"box\","
    "\"unit_of_measurement\":\"cm\","
    "\"icon\":\"mdi:human-male-height\""
    "%s}",
    S7_DEVICE_ID, state.c_str(), base.c_str(), dev);
  pubEntity("number", "height", p);

  // --- Select: sex (Chinese options) ---
  snprintf(p, sizeof(p),
    "{\"name\":\"\xe6\x80\xa7\xe5\x88\xab\",\"unique_id\":\"%s_sex\","
    "\"state_topic\":\"%s\","
    "\"command_topic\":\"%s/cmd/sex\","
    "\"value_template\":\"{{ value_json.sex }}\","
    "\"options\":[\"\xe7\x94\xb7\",\"\xe5\xa5\xb3\"],"
    "\"icon\":\"mdi:gender-male-female\""
    "%s}",
    S7_DEVICE_ID, state.c_str(), base.c_str(), dev);
  pubEntity("select", "sex", p);

  // --- Sensor: current recognized user ---
  snprintf(p, sizeof(p),
    "{\"name\":\"\xe5\xbd\x93\xe5\x89\x8d\xe7\x94\xa8\xe6\x88\xb7\",\"unique_id\":\"%s_user_name\","
    "\"state_topic\":\"%s\","
    "\"value_template\":\"{{ value_json.user_name }}\","
    "\"icon\":\"mdi:account-check\""
    "%s}",
    S7_DEVICE_ID, state.c_str(), dev);
  pubEntity("sensor", "user_name", p);

  // --- Switch: auto identify ---
  snprintf(p, sizeof(p),
    "{\"name\":\"\xe8\x87\xaa\xe5\x8a\xa8\xe8\xaf\x86\xe5\x88\xab\xe7\x94\xa8\xe6\x88\xb7\",\"unique_id\":\"%s_auto_identify\","
    "\"state_topic\":\"%s\","
    "\"command_topic\":\"%s/cmd/auto_identify\","
    "\"value_template\":\"{{ 'ON' if value_json.auto_identify else 'OFF' }}\","
    "\"payload_on\":\"ON\",\"payload_off\":\"OFF\","
    "\"icon\":\"mdi:account-search\""
    "%s}",
    S7_DEVICE_ID, state.c_str(), base.c_str(), dev);
  pubEntity("switch", "auto_identify", p);

  // --- Select: active user ---
  String opts = "[";
  bool firstOpt = true;
  for (uint8_t i = 0; i < MAX_USERS; i++) {
    if (!cfg.users[i].enabled) continue;
    if (!firstOpt) opts += ',';
    opts += '"'; opts += jsonEsc(cfg.users[i].name); opts += '"';
    firstOpt = false;
  }
  opts += "]";
  snprintf(p, sizeof(p),
    "{\"name\":\"\xe5\x88\x87\xe6\x8d\xa2\xe7\x94\xa8\xe6\x88\xb7\",\"unique_id\":\"%s_active_user\","
    "\"state_topic\":\"%s\","
    "\"command_topic\":\"%s/cmd/user\","
    "\"value_template\":\"{{ value_json.user_name }}\","
    "\"options\":%s,"
    "\"icon\":\"mdi:account-switch\""
    "%s}",
    S7_DEVICE_ID, state.c_str(), base.c_str(), opts.c_str(), dev);
  pubEntity("select", "active_user", p);
}

static void pubState(bool perUser = false) {
  if (!mqtt.connected()) return;
  String js = stateJson(false);
  mqtt.publish((topicBase()+"/state").c_str(), js.c_str(), true);
  if (perUser && m.userMatched) {
    String ut = topicBase() + "/user/" + String(cfg.activeUser) + "/state";
    mqtt.publish(ut.c_str(), js.c_str(), true);
  }
}

static void mqttCb(char *topic, byte *payload, unsigned int length) {
  String t(topic), msg;
  for (unsigned i = 0; i < length; i++) msg += (char)payload[i];
  msg.trim();
  String b = topicBase();

  if (t == b + "/cmd/impedance") {
    csDoImpedanceScan(); while(Serial.available())Serial.read(); rx.synced=false; calcBodyComp(); pubState();
  }
  else if (t == b + "/cmd/heater") {
    heaterSet(msg == "ON" || msg == "1"); pubState();
  }
  else if (t == b + "/cmd/age") {
    int v = msg.toInt();
    if (v >= 10 && v <= 99) { cfg.users[cfg.activeUser].age = (uint8_t)v; syncActiveUserFields(); saveConfig(); calcBodyComp(); pubState(); }
  }
  else if (t == b + "/cmd/height") {
    float v = msg.toFloat();
    if (v > 3.0f) v /= 100.0f;
    if (v >= 1.0f && v <= 2.5f) { cfg.users[cfg.activeUser].heightM = v; syncActiveUserFields(); saveConfig(); calcBodyComp(); pubState(); }
  }
  else if (t == b + "/cmd/sex") {
    if (msg == "\xe7\x94\xb7" || msg == "male" || msg == "1") {
      cfg.users[cfg.activeUser].male = 1; syncActiveUserFields(); saveConfig(); calcBodyComp(); pubState();
    } else if (msg == "\xe5\xa5\xb3" || msg == "female" || msg == "0") {
      cfg.users[cfg.activeUser].male = 0; syncActiveUserFields(); saveConfig(); calcBodyComp(); pubState();
    }
  }
  else if (t == b + "/cmd/auto_identify") {
    cfg.autoIdentify = (msg == "ON" || msg == "1") ? 1 : 0;
    saveConfig(); pubState();
  }
  else if (t == b + "/cmd/user") {
    for (uint8_t i = 0; i < MAX_USERS; i++) {
      if (cfg.users[i].enabled && msg == String(cfg.users[i].name)) {
        cfg.activeUser = i; syncActiveUserFields();
        m.userMatched = true; cpStr(m.matchedName, sizeof(m.matchedName), cfg.users[i].name);
        saveConfig(); calcBodyComp(); pubState();
        break;
      }
    }
  }
}

static void connectMqtt() {
  if (!cfg.mqttHost[0] || WiFi.status() != WL_CONNECTED) return;
  if (mqtt.connected() || millis() - lastMqttMs < MQTT_RECONNECT_MS) return;
  lastMqttMs = millis();
  mqtt.setServer(cfg.mqttHost, cfg.mqttPort ? cfg.mqttPort : 1883);
  mqtt.setCallback(mqttCb);
  mqtt.setBufferSize(1024);
  String cid = String(S7_DEVICE_ID) + "-" + String(ESP.getChipId(), HEX);
  bool ok = cfg.mqttUser[0]
    ? mqtt.connect(cid.c_str(), cfg.mqttUser, cfg.mqttPass)
    : mqtt.connect(cid.c_str());
  if (ok) {
    mqtt.subscribe((topicBase()+"/cmd/#").c_str());
    pubDiscovery();
    // Only publish state if we have real weight data;
    // otherwise keep HA's retained reading from previous session
    if (personOnScale || stableWeight >= WEIGHT_ON_THRESH)
      pubState();
  }
}

static void startAP() {
  if (apOn) return;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP((String("S7-") + String(ESP.getChipId(), HEX)).c_str());
  apOn = true;
}
static void stopAP() {
  if (!apOn) return;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apOn = false;
}
static void setupOTA() {
  if (otaOn) return;
  ArduinoOTA.setHostname(S7_DEVICE_ID);
  if (cfg.otaPass[0]) ArduinoOTA.setPassword(cfg.otaPass);
  ArduinoOTA.onStart([]{ heaterSet(false); });
  ArduinoOTA.begin();
  otaOn = true;
}

// ============================================================
//  Web UI & REST API
// ============================================================
static void handleRoot() {
  web.send_P(200, "text/html; charset=utf-8", WEB_UI_HTML);
}

static void handleConfig() {
  String o; o.reserve(1200);
  o += "{\"ssid\":\""; o += jsonEsc(cfg.ssid);
  o += "\",\"pass\":\""; o += jsonEsc(cfg.pass);
  o += "\",\"mh\":\""; o += jsonEsc(cfg.mqttHost);
  o += "\",\"mp\":"; o += String(cfg.mqttPort);
  o += ",\"mu\":\""; o += jsonEsc(cfg.mqttUser);
  o += "\",\"mw\":\""; o += jsonEsc(cfg.mqttPass);
  o += "\",\"op\":\""; o += jsonEsc(cfg.otaPass);
  o += "\",\"hp\":"; o += String(cfg.heaterPin);
  o += ",\"hmax\":"; o += String(cfg.heaterMaxSec);
  o += ",\"baud\":"; o += String(cfg.mcuBaud);
  o += ",\"whi\":"; o += String(cfg.weightHi);
  o += ",\"wlo\":"; o += String(cfg.weightLo);
  o += ",\"wdiv\":"; o += String(cfg.weightDiv, 2);
  o += ",\"woff\":"; o += String(cfg.weightOffset, 2);
  o += ",\"zs\":"; o += String(cfg.zScale, 3);
  o += ",\"zo\":"; o += String(cfg.zOffset, 1);
  o += ",\"active\":"; o += String(cfg.activeUser);
  o += ",\"auto\":"; o += String(cfg.autoIdentify ? 1 : 0);
  o += ",\"tol\":"; o += String(cfg.matchTolKg, 1);
  o += ",\"users\":[";
  for (uint8_t i = 0; i < MAX_USERS; i++) {
    if (i) o += ',';
    const UserProfile &u = cfg.users[i];
    char ub[140];
    snprintf(ub, sizeof(ub),
      "{\"idx\":%u,\"enabled\":%u,\"name\":\"%s\",\"male\":%u,\"age\":%u,\"heightM\":%.2f,\"lastWeight\":%.2f}",
      i, u.enabled ? 1 : 0, jsonEsc(u.name).c_str(), u.male ? 1 : 0, u.age, u.heightM, u.lastWeight);
    o += ub;
  }
  o += "]}";
  web.send(200, "application/json; charset=utf-8", o);
}

static void handleUserApi() {
  String op = web.arg("op");
  if (op == "save") {
    int idx = web.arg("idx").toInt();
    if (idx < 0 || idx >= MAX_USERS) {
      idx = -1;
      for (uint8_t i = 0; i < MAX_USERS; i++) {
        if (!cfg.users[i].enabled) { idx = i; break; }
      }
    }
    if (idx < 0) { web.send(200, "text/plain", "FULL"); return; }
    UserProfile &u = cfg.users[idx];
    u.enabled = 1;
    cpStr(u.name, sizeof(u.name), web.arg("name").c_str());
    u.male = web.arg("sex").toInt() ? 1 : 0;
    int age = web.arg("age").toInt();
    u.age = (age >= 10 && age <= 99) ? (uint8_t)age : 28;
    float ht = web.arg("ht").toFloat();
    if (ht > 3.0f) ht /= 100.0f;
    u.heightM = (ht >= 0.8f && ht <= 2.5f) ? ht : 1.75f;
    float wt = web.arg("wt").toFloat();
    if (wt >= 0.0f && wt <= 250.0f) u.lastWeight = wt;
    syncActiveUserFields();
    saveConfig();
    if (mqtt.connected()) pubDiscovery();
    calcBodyComp(); pubState();
    web.send(200, "text/plain", "OK");
    return;
  }
  if (op == "del") {
    int idx = web.arg("idx").toInt();
    uint8_t cnt = 0;
    for (uint8_t i = 0; i < MAX_USERS; i++) if (cfg.users[i].enabled) cnt++;
    if (cnt > 1 && idx >= 0 && idx < MAX_USERS) {
      memset(&cfg.users[idx], 0, sizeof(UserProfile));
      syncActiveUserFields();
      saveConfig();
      if (mqtt.connected()) pubDiscovery();
      web.send(200, "text/plain", "OK");
      return;
    }
    web.send(200, "text/plain", "NO");
    return;
  }
  if (op == "select") {
    int idx = web.arg("idx").toInt();
    if (idx >= 0 && idx < MAX_USERS && cfg.users[idx].enabled) {
      cfg.activeUser = (uint8_t)idx;
      syncActiveUserFields();
      m.userMatched = true;
      cpStr(m.matchedName, sizeof(m.matchedName), cfg.users[idx].name);
      saveConfig();
      calcBodyComp();
      pubState();
      web.send(200, "text/plain", "OK");
      return;
    }
    web.send(200, "text/plain", "NO");
    return;
  }
  if (op == "auto") {
    cfg.autoIdentify = web.arg("val").toInt() ? 1 : 0;
    saveConfig(); pubState();
    web.send(200, "text/plain", "OK");
    return;
  }
  if (op == "tol") {
    float v = web.arg("val").toFloat();
    if (v >= 1.0f && v <= 20.0f) { cfg.matchTolKg = v; saveConfig(); }
    web.send(200, "text/plain", "OK");
    return;
  }
  web.send(200, "text/plain", "NO");
}

static void handleDebug() {
  String p; p.reserve(1024);
  p += F("=== CS1258 ===\n");
  p += m.csLog;
  p += F("\nshort_adc: "); p += String(m.shortAdc);
  p += F("  cal_a: "); p += String(m.calA);
  p += F("  cal_b: "); p += String(m.calB);
  struct ChD{const char*n;ChResult*r;};
  ChD chs[]={{"EB lrLeg",&m.lrLeg},{"BE rlLeg",&m.rlLeg},{"14 lrHand",&m.lrHand},
    {"DB rLeg",&m.rLeg},{"8E lLeg",&m.lLeg},{"3C lhLl",&m.lhLl},
    {"28 lhRl",&m.lhRl},{"7D rhLl",&m.rhLl},{"69 rhRl",&m.rhRl}};
  for(auto&c:chs){char ln[60];snprintf(ln,sizeof(ln),"\n  %s: raw=%lu ohm=%u",c.n,(unsigned long)c.r->raw,c.r->ohm);p+=ln;}
  p += F("\nbodyRes: "); p += String(m.bodyRes);
  p += F("  zEff: "); p += String(m.zEffOhm,1);
  p += F("  valid: "); p += m.bodyValid ? F("YES") : F("NO");
  p += F("\n\n=== MCU UART ===\nbaud: "); p += String(cfg.mcuBaud);
  p += F("\nlast 0x10 ("); p += String(m.lastCmd10Len); p += F("B): ");
  p += m.lastCmd10Len ? hexDump(m.lastCmd10, m.lastCmd10Len) : F("(none)");
  web.send(200, "text/plain; charset=utf-8", p);
}

static void applySave() {
  if(web.hasArg("ssid"))cpStr(cfg.ssid,sizeof(cfg.ssid),web.arg("ssid").c_str());
  if(web.hasArg("pass"))cpStr(cfg.pass,sizeof(cfg.pass),web.arg("pass").c_str());
  if(web.hasArg("mh"))cpStr(cfg.mqttHost,sizeof(cfg.mqttHost),web.arg("mh").c_str());
  if(web.hasArg("mp"))cfg.mqttPort=(uint16_t)web.arg("mp").toInt();
  if(web.hasArg("mu"))cpStr(cfg.mqttUser,sizeof(cfg.mqttUser),web.arg("mu").c_str());
  if(web.hasArg("mw"))cpStr(cfg.mqttPass,sizeof(cfg.mqttPass),web.arg("mw").c_str());
  if(web.hasArg("op"))cpStr(cfg.otaPass,sizeof(cfg.otaPass),web.arg("op").c_str());
  if(web.hasArg("baud")){uint32_t b=(uint32_t)web.arg("baud").toInt();if(b>=9600&&b<=115200)cfg.mcuBaud=b;}
  if(web.hasArg("whi"))cfg.weightHi=(uint8_t)web.arg("whi").toInt();
  if(web.hasArg("wlo"))cfg.weightLo=(uint8_t)web.arg("wlo").toInt();
  if(web.hasArg("wdiv")){float d=web.arg("wdiv").toFloat();if(d>0)cfg.weightDiv=d;}
  if(web.hasArg("woff"))cfg.weightOffset=web.arg("woff").toFloat();
  if(web.hasArg("zs"))cfg.zScale=web.arg("zs").toFloat();
  if(web.hasArg("zo"))cfg.zOffset=web.arg("zo").toFloat();
  if(web.hasArg("hp"))cfg.heaterPin=(int8_t)web.arg("hp").toInt();
  if(web.hasArg("hmax")){int v=web.arg("hmax").toInt();if(v>0&&v<=600)cfg.heaterMaxSec=(uint16_t)v;}
  if(cfg.mqttPort==0)cfg.mqttPort=1883;
  if(cfg.weightDiv<=0)cfg.weightDiv=100;
  if(cfg.heaterMaxSec==0||cfg.heaterMaxSec>600)cfg.heaterMaxSec=60;
  saveConfig();
}

static void setupWeb() {
  if(cfg.otaPass[0])httpUpdater.setup(&web,"/update","admin",cfg.otaPass);
  else httpUpdater.setup(&web,"/update");
  web.on("/",HTTP_GET,handleRoot);
  web.on("/api/state",HTTP_GET,[]{web.send(200,"application/json; charset=utf-8",stateJson(true));});
  web.on("/api/config",HTTP_GET,handleConfig);
  web.on("/api/user",HTTP_POST,handleUserApi);
  web.on("/api/debug",HTTP_GET,handleDebug);
  web.on("/api/save",HTTP_POST,[]{
    uint32_t ob=cfg.mcuBaud;
    applySave();
    if(cfg.mcuBaud!=ob){Serial.end();Serial.begin(cfg.mcuBaud);}
    mqtt.disconnect();
    web.send(200,"text/plain","OK");
    if(web.arg("reconn")=="1"){wifiReconnectPending=true;wifiReconnectAt=millis()+500;}
  });
  web.on("/api/reboot",HTTP_POST,[]{web.send(200,"text/plain","OK");delay(200);ESP.restart();});
  web.on("/impedance",HTTP_POST,[]{csDoImpedanceScan();while(Serial.available())Serial.read();rx.synced=false;calcBodyComp();pubState(true);web.send(200,"text/plain","OK");});
  web.on("/heater",HTTP_POST,[]{heaterSet(web.arg("on")=="1");pubState();web.send(200,"text/plain","OK");});
  web.begin();
}

void setup() {
  loadConfig(); Serial.begin(cfg.mcuBaud); delay(50);
  heaterSet(false);
  pinMode(PIN_CS,OUTPUT);pinMode(PIN_CLK,OUTPUT);pinMode(PIN_DIO,INPUT);
  digitalWrite(PIN_CS,HIGH);digitalWrite(PIN_CLK,HIGH);
  WiFi.mode(WIFI_STA);WiFi.hostname(S7_DEVICE_ID);
  if(cfg.ssid[0]) WiFi.begin(cfg.ssid,cfg.pass);
  else startAP();
  setupWeb();setupOTA();
  memset(&rx,0,sizeof(rx));memset(&m,0,sizeof(m));
}

void loop() {
  // Core services
  if (wifiReconnectPending && (int32_t)(millis()-wifiReconnectAt) >= 0) {
    wifiReconnectPending = false;
    WiFi.begin(cfg.ssid, cfg.pass);
    lastWifiMs = millis();
  }
  if(cfg.ssid[0]&&WiFi.status()!=WL_CONNECTED&&!wifiReconnectPending&&millis()-lastWifiMs>WIFI_RETRY_MS){
    lastWifiMs=millis();WiFi.begin(cfg.ssid,cfg.pass);
  }
  connectMqtt(); mqtt.loop(); web.handleClient(); ArduinoOTA.handle(); uartPoll();

  // Auto-manage AP: stay pure STA when connected, fallback to AP if disconnected > 15s
  static uint32_t staConnectedSince = 0;
  static uint32_t staDisconnectedSince = 0;
  if (WiFi.status() == WL_CONNECTED) {
    staDisconnectedSince = 0;
    if (staConnectedSince == 0) staConnectedSince = millis();
    if (apOn && millis() - staConnectedSince > 3000) stopAP();
  } else {
    staConnectedSince = 0;
    if (staDisconnectedSince == 0) staDisconnectedSince = millis();
    if (!apOn && (!cfg.ssid[0] || millis() - staDisconnectedSince > 15000)) startAP();
  }

  // Heater auto-off
  if(heaterOn&&heaterOffMs&&(int32_t)(millis()-heaterOffMs)>=0){
    heaterSet(false); pubState();
  }

  // ---- Weight debounce & auto-measurement ----
  bool onScale = m.weightKg >= WEIGHT_ON_THRESH;

  if (onScale) {
    if (!personOnScale) {
      // Just stepped on — start fresh measurement session
      personOnScale    = true;
      measurementDone  = false;
      m.bodyValid      = false;
      // Don't clear body comp values here -- keep previous reading
      // visible in HA until the new scan completes.
      stableWeight     = m.weightKg;
      weightStableSince= millis();
    } else {
      // Still on scale -- track stability
      // Once measurement is done, freeze stableWeight so stepping-off
      // transitions don't overwrite the good reading.
      if (!measurementDone) {
        float diff = m.weightKg - stableWeight;
        if (diff < 0) diff = -diff;
        if (diff > WEIGHT_STABLE_DELTA) {
          stableWeight     = m.weightKg;
          weightStableSince= millis();
        }
      }
    }

    bool stable = (millis() - weightStableSince >= WEIGHT_STABLE_MS);

    // Auto impedance scan when weight is stable
    if (stable && !measurementDone && millis() - m.lastImpedMs > IMPEDANCE_COOL_MS) {
      identifyUser(stableWeight);
      csDoImpedanceScan();
      // Flush stale UART bytes accumulated during blocking scan
      while (Serial.available()) Serial.read();
      rx.synced = false;
      calcBodyComp();
      if (m.bodyValid) {
        measurementDone = true;
        if (m.userMatched) {
          cfg.users[cfg.activeUser].lastWeight = stableWeight;
          saveConfig();
        }
        pushHistory(stableWeight);
        pubState(true);
      }
    }

    // Periodic MQTT publish while standing on scale (only after measurement done)
    static uint32_t lp = 0;
    if (stable && measurementDone && m.mcuAlive && millis() - lp > 3000) { lp = millis(); pubState(); }

  } else {
    if (personOnScale) {
      // Just stepped off
      personOnScale = false;
      // Only publish final retained reading if body comp was completed.
      // Otherwise keep HA's existing retained data from last good session.
      if (measurementDone)
        pubState(true);
    }
    // Off-scale: no MQTT publish, HA retains last measurement
  }
}

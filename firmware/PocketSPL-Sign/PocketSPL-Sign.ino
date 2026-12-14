// PocketSPL stage sign
// Adafruit Matrix Portal S3 + one 64x32 HUB75 LED panel.
// Joins the venue WiFi, finds the PocketSPL meter on that network by itself, and shows the meter's current level
// in big digits: green, amber near the venue limit, flashing red at or over it. Same colours as the meter.
//
// Buttons (on the side of the case):
//   RESTART     the board's reset button
//   WIFI SETUP  hold 3 s: the sign makes its own WiFi "PSPL-SIGN"; join it on a phone and pick the venue WiFi
//   BRIGHTNESS  press: steps through 4 brightness levels (remembered)
#define SIGN_VERSION "1.0.5"
const char FW_ID[] = "POCKETSPL-FW SIGN " SIGN_VERSION ";";

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <Update.h>
#include <Adafruit_Protomatter.h>

// ---------- panel (Matrix Portal S3 pins, from Adafruit) ----------
uint8_t rgbPins[]  = {42, 41, 40, 38, 39, 37};
uint8_t addrPins[] = {45, 36, 48, 35, 21};
Adafruit_Protomatter matrix(64, 6, 1, rgbPins, 4, addrPins, 2, 47, 14, true);   // 64 wide, 6-bit colour, 4 address lines = 32 rows

const int BTN_UP = 6, BTN_DOWN = 7;            // WIFI SETUP, BRIGHTNESS (pressed = LOW)
const char* AP_NAME = "PSPL-SIGN";
const uint8_t BRI[4] = {60, 110, 170, 255};      // brightness levels (the panel stays well inside the 3 A supply)

Preferences prefs;
String wSsid, wPass, meterSet;                  // meterSet: blank = find the meter automatically, else its address
int bri = 2;
bool setupMode = false;

WebServer web(80);
DNSServer dns;

// ---------- drawing ----------
uint16_t col(uint8_t r, uint8_t g, uint8_t b) {
  uint16_t k = BRI[bri];
  return matrix.color565(r * k / 255, g * k / 255, b * k / 255);
}
uint16_t cGreen() { return col(0, 255, 40); }
uint16_t cAmber() { return col(255, 150, 0); }
uint16_t cRed()   { return col(255, 0, 0); }
uint16_t cGrey()  { return col(110, 110, 110); }
uint16_t cWhite() { return col(255, 255, 255); }

// 7-segment digit, 18 x 28, strokes 4 thick
const uint8_t SEG[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};   // bits: a b c d e f g
void digit(int x, int y, int d, uint16_t c) {
  const int w = 18, h = 28, t = 4, m = h / 2;
  uint8_t s = d < 0 ? 0x40 : SEG[d];             // d < 0: a dash
  if (s & 0x01) matrix.fillRect(x, y, w, t, c);                 // a
  if (s & 0x02) matrix.fillRect(x + w - t, y, t, m + 1, c);     // b
  if (s & 0x04) matrix.fillRect(x + w - t, y + m - 1, t, m + 1, c);   // c
  if (s & 0x08) matrix.fillRect(x, y + h - t, w, t, c);         // d
  if (s & 0x10) matrix.fillRect(x, y + m - 1, t, m + 1, c);     // e
  if (s & 0x20) matrix.fillRect(x, y, t, m + 1, c);             // f
  if (s & 0x40) matrix.fillRect(x, y + m - t / 2, w, t, c);     // g
}
// A "1" is drawn narrow (a 4-wide bar with a small flag at the top, like a printed 1) instead of the right-hand side
// of a full-width digit, so the digits stay evenly spaced: "101" reads as 101, not "|  0  |" with big gaps, and the
// flag stops "111" or "71" looking like plain bars.
int glyphW(char ch) { return ch == '1' ? 8 : 18; }
void one(int x, int y, uint16_t c) {
  matrix.fillRect(x + 4, y, 4, 28, c);          // the bar, on the right like a 7-segment 1
  matrix.fillRect(x, y + 2, 4, 3, c);           // the flag, sloping down to the left
  matrix.fillRect(x + 2, y, 2, 2, c);
}
void number(int v, uint16_t fg) {               // 2 or 3 big digits, centred
  char b[5]; snprintf(b, sizeof(b), "%d", v);
  int n = strlen(b), W = (n - 1) * 3;
  for (int i = 0; i < n; i++) W += glyphW(b[i]);
  int x = (64 - W) / 2;
  for (int i = 0; i < n; i++) {
    if (b[i] == '1') one(x, 2, fg);
    else digit(x, 2, b[i] - '0', fg);
    x += glyphW(b[i]) + 3;
  }
}
void dashes(uint16_t fg) { int x = (64 - 39) / 2; digit(x, 2, -1, fg); digit(x + 21, 2, -1, fg); }
void textLines(const char* a, const char* b, const char* c, uint16_t fg) {   // up to 3 centred lines
  const char* L[3] = {a, b, c}; int n = 0;
  for (int i = 0; i < 3; i++) if (L[i]) n++;
  int y = (32 - n * 10) / 2 + 1;
  matrix.setTextSize(1); matrix.setTextWrap(false); matrix.setTextColor(fg);
  for (int i = 0; i < 3; i++) if (L[i]) {
    matrix.setCursor((64 - (int)strlen(L[i]) * 6) / 2 + 1, y); matrix.print(L[i]); y += 10;
  }
}

// ---------- meter ----------
IPAddress meterIp; bool haveMeter = false;
uint32_t lastFindAt = 0, lastGoodAt = 0;
int fails = 0;
WiFiClient tcp;
HTTPClient http;

String serialNo;
char updKey[17];                                  // made fresh each start and given only to the meter: updates must carry it
bool getLive(IPAddress ip, String& body, uint16_t timeout) {
  http.setReuse(true); http.setTimeout(timeout); http.setConnectTimeout(timeout);
  if (!http.begin(tcp, ip.toString(), 80, String("/api/live?sign=") + serialNo + "&v=" SIGN_VERSION "&k=" + updKey)) return false;
  int code = http.GET();
  bool ok = code == 200;
  if (ok) body = http.getString();
  http.end();                                     // keeps the connection open for the next one (setReuse)
  return ok && body.indexOf("\"amb\"") > 0;      // only a PocketSPL meter answers like this
}

bool findMeter() {
  String body;
  if (meterSet.length()) {                        // set by hand: an IP address or a name
    IPAddress ip;
    if (!ip.fromString(meterSet)) { String h = meterSet; h.replace(".local", ""); ip = MDNS.queryHost(h, 2000); }
    if (ip != IPAddress(0, 0, 0, 0) && getLive(ip, body, 2000)) { meterIp = ip; return true; }
    return false;
  }
  int n = MDNS.queryService("http", "tcp");       // every web server on the network that announces itself
  for (int i = 0; i < n; i++) {
    IPAddress ip = MDNS.address(i);
    if (ip == WiFi.localIP() || ip == IPAddress(0, 0, 0, 0)) continue;
    if (getLive(ip, body, 1500)) { meterIp = ip; return true; }
  }
  if (WiFi.gatewayIP() == IPAddress(192, 168, 4, 1) && getLive(IPAddress(192, 168, 4, 1), body, 1500)) {   // joined the meter's own WiFi
    meterIp = IPAddress(192, 168, 4, 1); return true;
  }
  return false;
}

// ---------- reading + colour ----------
float jNum(const String& s, const char* key, bool& ok) {
  String k = String("\"") + key + "\":"; int i = s.indexOf(k);
  ok = false; if (i < 0) return 0;
  i += k.length(); if (s.startsWith("null", i)) return 0;
  ok = true; return s.substring(i, i + 12).toFloat();
}
bool jTrue(const String& s, const char* key) { String k = String("\"") + key + "\":true"; return s.indexOf(k) >= 0; }

enum Show { S_START, S_WIFI, S_FIND, S_LEVEL, S_NOSIG, S_FAULT, S_STANDBY };
Show show = S_START;
float level = 0; bool haveLevel = false;
float ambAt = 95, redAt = 98;
int held = -1; uint32_t heldAt = 0;               // colour shown, held at least 2 s so it doesn't flicker
uint32_t toastUntil = 0; char toast[12] = "";

void paint() {
  uint32_t now = millis();
  bool flashOn = (now / 400) % 2 == 0;
  matrix.fillScreen(0);
  if (now < toastUntil) { textLines(toast, nullptr, nullptr, cWhite()); matrix.show(); return; }
  switch (show) {
    case S_START:   textLines("PocketSPL", "SIGN", nullptr, cWhite()); break;
    case S_WIFI:    textLines("JOINING", "WIFI", nullptr, cGrey()); break;
    case S_FIND:    textLines("FINDING", "METER", nullptr, cGrey()); break;
    case S_NOSIG:   textLines("NO", "SIGNAL", nullptr, cGrey()); break;
    case S_FAULT:   textLines("CHECK", "MIC", nullptr, cGrey()); break;
    case S_STANDBY: textLines("STANDBY", nullptr, nullptr, cGrey()); break;
    case S_LEVEL: {
      uint16_t c = held == 2 ? cRed() : held == 1 ? cAmber() : held == 0 ? cGreen() : cGrey();
      int v = haveLevel ? constrain((int)lroundf(level), 0, 199) : -1;
      if (held == 2 && flashOn) {                 // over: flashes between a solid red sign and red digits
        matrix.fillScreen(c);
        if (v >= 0) number(v, 0); else dashes(0);
      } else {
        matrix.drawRect(0, 0, 64, 32, c);
        if (v >= 0) number(v, c); else dashes(c);
      }
      break;
    }
  }
  matrix.show();
}

void takeReading(const String& b) {
  bool ok;
  if (jTrue(b, "fault")) { show = S_FAULT; held = -1; return; }
  if (jTrue(b, "standby")) { show = S_STANDBY; held = -1; return; }
  float a = jNum(b, "amb", ok); if (ok) ambAt = a;
  float r = jNum(b, "red", ok); if (ok) redAt = r;
  level = jNum(b, "now", haveLevel);
  int st = !haveLevel ? -1 : level >= redAt ? 2 : level >= ambAt ? 1 : 0;
  uint32_t now = millis();
  if (show != S_LEVEL) { held = st; heldAt = now; }
  else if (st >= held || now - heldAt > 2000) { if (st != held || st >= 0) heldAt = now; held = st; }
  show = S_LEVEL;
}

// ---------- WiFi setup (its own WiFi + a page to pick the venue WiFi) ----------
String htmlEsc(const String& s) {
  String o; for (char c : s) { if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '&') o += "&amp;"; else if (c == '"') o += "&quot;"; else o += c; }
  return o;
}
String scanOptions;
void setupPage() {
  String p = F("<!DOCTYPE html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>PocketSPL sign</title><style>body{font-family:-apple-system,Arial,sans-serif;max-width:420px;margin:20px auto;padding:0 16px;background:#111;color:#eee}"
    "h1{font-size:22px}label{display:block;margin:14px 0 4px;font-weight:600}input,select{width:100%;padding:10px;font-size:16px;box-sizing:border-box;border-radius:8px;border:1px solid #555;background:#222;color:#eee}"
    "button{margin-top:20px;width:100%;padding:14px;font-size:17px;font-weight:700;border:0;border-radius:8px;background:#0b8a3a;color:#fff}.n{color:#999;font-size:14px}</style></head><body>"
    "<h1>PocketSPL stage sign</h1><p class=n>Version " SIGN_VERSION ". Pick the venue WiFi the meter is on.</p><form method=post action=/save>"
    "<label>WiFi network</label><select name=pick onchange=\"document.getElementById('s').value=this.value\"><option value=''>Choose...</option>");
  p += scanOptions;
  p += F("</select><label>or type its name</label><input id=s name=ssid value='");
  p += htmlEsc(wSsid);
  p += F("'><label>WiFi password</label><input name=pass type=password placeholder='(unchanged if left blank)'>"
         "<label>Meter address (optional)</label><input name=meter placeholder='blank = find it automatically' value='");
  p += htmlEsc(meterSet);
  p += F("'><p class=n>Leave the meter address blank and the sign finds the meter by itself. Only fill it in (e.g. 192.168.1.50) "
         "if there's more than one meter on this WiFi.</p><button>Save and restart</button></form></body></html>");
  web.send(200, "text/html", p);
}
void savePage() {
  String s = web.arg("ssid"); s.trim();
  if (!s.length()) { web.send(200, "text/html", "<meta name=viewport content='width=device-width'><p>Pick or type a WiFi name. <a href=/>Back</a>"); return; }
  prefs.putString("ssid", s);
  if (web.arg("pass").length() || s != wSsid) prefs.putString("pass", web.arg("pass"));
  String m = web.arg("meter"); m.trim(); prefs.putString("meter", m);
  web.send(200, "text/html", "<meta name=viewport content='width=device-width'><body style='font-family:Arial;background:#111;color:#eee;padding:20px'>"
                             "<h2>Saved</h2><p>The sign is restarting and joining " + htmlEsc(s) + ". You can close this page.");
  delay(800); ESP.restart();
}
void startSetup() {
  setupMode = true;
  show = S_START; matrix.fillScreen(0); textLines("WIFI SETUP", "JOIN WIFI", AP_NAME, cWhite()); matrix.show();
  WiFi.mode(WIFI_AP_STA);
  int n = WiFi.scanNetworks();
  for (int i = 0; i < n; i++) {
    String s = WiFi.SSID(i); if (!s.length() || scanOptions.indexOf(">" + htmlEsc(s) + "<") >= 0) continue;
    scanOptions += "<option value=\"" + htmlEsc(s) + "\">" + htmlEsc(s) + "</option>";
  }
  WiFi.softAP(AP_NAME);
  dns.start(53, "*", WiFi.softAPIP());
  web.on("/", setupPage);
  web.on("/save", HTTP_POST, savePage);
  web.onNotFound([]() { web.sendHeader("Location", "http://192.168.4.1/"); web.send(302, "text/plain", ""); });   // phones open the page by themselves
  web.begin();
}

// ---------- USB commands (the PocketSPL Workshop) ----------
String chipId() {                               // 12 hex characters from the chip's factory MAC: can't be changed
  uint64_t mac = ESP.getEfuseMac(); char b[13];
  for (int i = 0; i < 6; i++) snprintf(b + i * 2, 3, "%02X", (uint8_t)(mac >> (8 * i)));
  return String(b);
}
String makeSerial() {                           // "sn 0003" sets SIGN-0003, otherwise from the chip
  String s = prefs.getString("sn", "");
  if (s.length()) return s;
  uint64_t mac = ESP.getEfuseMac(); char b[16];
  snprintf(b, sizeof(b), "SIGN-%06lX", (unsigned long)((mac >> 24) & 0xFFFFFF));
  return String(b);
}
String cmdBuf;
void command(String s) {
  s.trim();
  if (s == "info") {
    Serial.printf("Model PS-SIGN\nSoftware v%s\nSerial %s\nBoard MPS3\nLicence ID %s\n", SIGN_VERSION, serialNo.c_str(), chipId().c_str());
    return;
  }
  if (s.startsWith("sn ")) {
    String v = s.substring(3); v.trim();
    if (v == "auto") prefs.putString("sn", "");
    else {
      bool ok = v.length() >= 1 && v.length() <= 8;
      for (unsigned i = 0; ok && i < v.length(); i++) if (!(isalnum((unsigned char)v[i]) || v[i] == '-')) ok = false;
      if (!ok) { Serial.println("Use 1 to 8 letters, digits or dashes, e.g. sn 0003"); return; }
      prefs.putString("sn", "SIGN-" + v);
    }
    serialNo = makeSerial();
    Serial.println("Serial number: " + serialNo);
    return;
  }
  if (s == "wifi reset") {                        // forget the venue WiFi and the meter address, then start WiFi setup
    prefs.remove("ssid"); prefs.remove("pass"); prefs.remove("meter"); prefs.putBool("setup", true);
    Serial.println("WiFi reset to setup (PSPL-SIGN). Restarting.");
    delay(300); ESP.restart();
  }
  if (s == "status") {
    Serial.printf("Sign %s v%s\n", serialNo.c_str(), SIGN_VERSION);
    if (setupMode) Serial.println("WiFi setup: join PSPL-SIGN on a phone");
    else Serial.printf("WiFi %s: %s %s\n", wSsid.c_str(), WiFi.status() == WL_CONNECTED ? "connected" : "not connected",
                       WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString().c_str() : "");
    Serial.printf("Meter %s\n", haveMeter ? meterIp.toString().c_str() : (meterSet.length() ? ("not found at " + meterSet).c_str() : "not found yet"));
    if (show == S_LEVEL && haveLevel) Serial.printf("Level %.1f (amber %.0f, red %.0f)\n", level, ambAt, redAt);
    Serial.printf("Brightness %d/4\n", bri + 1);
    return;
  }
  if (s == "help" || s.length()) Serial.println("Commands: info, status, sn 0003, sn auto, wifi reset");
}
void serialIn() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') { if (cmdBuf.length()) { command(cmdBuf); cmdBuf = ""; } }
    else if (cmdBuf.length() < 80) cmdBuf += c;
  }
}

// ---------- software updates, sent by the phone from the meter's Software page ----------
bool updating = false, updOk = false, updSawId = false; String updErr; size_t updGot = 0, updTotal = 0; uint32_t updAt = 0;
String updTail;                                   // end of the last chunk, so the ID check works across chunks
void cors() { web.sendHeader("Access-Control-Allow-Origin", "*"); web.sendHeader("Access-Control-Allow-Headers", "*"); web.sendHeader("Cache-Control", "no-store"); }
void updPaint() {
  matrix.fillScreen(0);
  char b[12]; snprintf(b, sizeof(b), "%d%%", updTotal ? (int)(updGot * 100 / updTotal) : 0);
  textLines("UPDATING", b, nullptr, cWhite());
  if (updTotal) matrix.fillRect(2, 28, (int)(60 * updGot / updTotal), 2, cGreen());
  matrix.show();
}
void updUpload() {
  HTTPUpload& up = web.upload();
  if (up.status == UPLOAD_FILE_START) {
    updating = true; updOk = false; updSawId = false; updErr = ""; updGot = 0; updTail = ""; updAt = millis();
    updTotal = web.hasArg("size") ? web.arg("size").toInt() : 0;
    // Only the meter's Software page knows this sign's key (and only gives it out when its settings are unlocked),
    // so another device on the venue WiFi can't load its own software onto the sign.
    if (web.arg("k") != updKey) updErr = "Locked. Update the sign from the meter's Software page.";
    else if (!Update.begin(updTotal > 0 ? updTotal : UPDATE_SIZE_UNKNOWN)) updErr = String("Couldn't start: ") + Update.errorString();
    if (updErr.length()) updating = false; else updPaint();
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (updErr.length()) return;
    if (updGot == 0 && up.currentSize && up.buf[0] != 0xE9) { updErr = "That isn't stage sign software."; Update.abort(); return; }
    if (!updSawId) {                              // only stage sign software carries this
      String w = updTail; w.reserve(up.currentSize + 40);
      for (size_t i = 0; i < up.currentSize; i++) w += (char)(up.buf[i] ? up.buf[i] : 1);
      if (w.indexOf("POCKETSPL-FW SIGN ") >= 0) updSawId = true;
      updTail = w.substring(w.length() > 24 ? w.length() - 24 : 0);
    }
    if (Update.write(up.buf, up.currentSize) != up.currentSize) { updErr = String("Write failed: ") + Update.errorString(); Update.abort(); return; }
    updGot += up.currentSize;
    if (millis() - updAt > 250) { updAt = millis(); updPaint(); }
  } else if (up.status == UPLOAD_FILE_END) {
    if (updErr.length()) return;
    if (!updSawId) { updErr = "That isn't stage sign software."; Update.abort(); return; }
    if (Update.end(true)) updOk = true; else updErr = String("Couldn't finish: ") + Update.errorString();
  } else if (up.status == UPLOAD_FILE_ABORTED) { Update.abort(); updErr = "The upload stopped part way. Nothing was changed."; }
}
void updDone() {
  cors();
  if (updOk) {
    web.send(200, "application/json", "{\"ok\":true}");
    matrix.fillScreen(0); textLines("UPDATED", "RESTART", nullptr, cGreen()); matrix.show();
    delay(800); ESP.restart();
  }
  String e = updErr.length() ? updErr : String("Nothing was received.");
  e.replace("\"", "'");
  web.send(200, "application/json", "{\"ok\":false,\"err\":\"" + e + "\"}");
  updating = false;
}
void startWeb() {                                 // normal running: details + updates
  web.on("/api/info", HTTP_GET, []() { cors(); web.send(200, "application/json",
    String("{\"model\":\"PS-SIGN\",\"serial\":\"") + serialNo + "\",\"v\":\"" SIGN_VERSION "\"}"); });
  web.on("/api/update", HTTP_POST, updDone, updUpload);
  web.on("/api/update", HTTP_OPTIONS, []() { cors(); web.sendHeader("Access-Control-Allow-Methods", "POST, OPTIONS"); web.send(204); });
  web.onNotFound([]() { cors(); web.send(404, "text/plain", "PocketSPL stage sign"); });
  web.begin();
}

// ---------- buttons ----------
uint32_t upSince = 0; bool downWas = false;
void buttons() {
  uint32_t now = millis();
  bool up = digitalRead(BTN_UP) == LOW, down = digitalRead(BTN_DOWN) == LOW;
  if (up) { if (!upSince) upSince = now; if (!setupMode && now - upSince > 3000) { prefs.putBool("setup", true); ESP.restart(); } }
  else upSince = 0;
  if (down && !downWas) {
    bri = (bri + 1) % 4; prefs.putUChar("bri", bri);
    snprintf(toast, sizeof(toast), "BRIGHT %d/4", bri + 1); toastUntil = now + 1200;
  }
  downWas = down;
}

void setup() {
  snprintf(updKey, sizeof(updKey), "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
  Serial.begin(115200);
  pinMode(BTN_UP, INPUT_PULLUP); pinMode(BTN_DOWN, INPUT_PULLUP);
  prefs.begin("sign", false);
  wSsid = prefs.getString("ssid", ""); wPass = prefs.getString("pass", ""); meterSet = prefs.getString("meter", "");
  bri = constrain(prefs.getUChar("bri", 2), 0, 3);
  serialNo = makeSerial();
  if (matrix.begin() != PROTOMATTER_OK) { Serial.println("Panel didn't start"); }
  paint();
  Serial.println(FW_ID);
  bool wantSetup = prefs.getBool("setup", false) || !wSsid.length() || digitalRead(BTN_UP) == LOW;
  prefs.remove("setup");
  if (wantSetup) { startSetup(); return; }
  WiFi.mode(WIFI_STA); WiFi.setHostname("pocketspl-sign"); WiFi.setAutoReconnect(true); WiFi.setSleep(false);
  WiFi.begin(wSsid.c_str(), wPass.c_str());
  startWeb();
  show = S_WIFI;
}

bool mdnsUp = false;
uint32_t lastPoll = 0, lastPaint = 0;
void loop() {
  uint32_t now = millis();
  buttons();
  serialIn();
  if (setupMode) {
    dns.processNextRequest(); web.handleClient();
    if (now - lastPaint > 500) { lastPaint = now; matrix.fillScreen(0); textLines("WIFI SETUP", "JOIN WIFI", AP_NAME, cWhite()); matrix.show(); }
    delay(2); return;
  }
  web.handleClient();
  if (updating) { if (millis() - updAt > 30000) updating = false; delay(1); return; }   // no polling while an update comes in
  if (WiFi.status() != WL_CONNECTED) {
    if (show != S_WIFI) { show = S_WIFI; held = -1; }
    haveMeter = false; mdnsUp = false;
  } else {
    if (!mdnsUp) { MDNS.end(); mdnsUp = MDNS.begin("pocketspl-sign"); }
    if (!haveMeter) {
      if (show == S_WIFI) show = S_FIND;
      if (now - lastFindAt > 3000 || !lastFindAt) {
        paint();
        haveMeter = findMeter(); lastFindAt = millis(); fails = 0;
        if (haveMeter) { lastGoodAt = millis(); Serial.printf("Meter at %s\n", meterIp.toString().c_str()); }
        else if (show != S_FIND && show != S_NOSIG) show = S_NOSIG;
      }
    } else if (now - lastPoll >= 300) {
      lastPoll = now;
      String b;
      if (getLive(meterIp, b, 1500)) { fails = 0; lastGoodAt = millis(); takeReading(b); }
      else if (++fails >= 3) { show = S_NOSIG; held = -1; }
      if (fails >= 10) { haveMeter = false; lastFindAt = 0; }     // meter may have a new address: look again
    }
  }
  if (millis() - lastPaint >= 50) { lastPaint = millis(); paint(); }
  delay(2);
}

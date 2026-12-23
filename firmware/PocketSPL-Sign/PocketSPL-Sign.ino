// PocketSPL stage sign
// Adafruit Matrix Portal S3 + one 64x32 HUB75 LED panel.
// Standalone units follow their paired meter over venue Wi-Fi. Integrated units read the internal cable
// in big digits: green, amber near the venue limit, steady red at or over it. Same colours as the meter.
//
// Buttons (on the side of the case):
//   RESTART     the board's reset button
//   WIFI        tap for meter app pairing, tap again to cancel
//   WIFI SETUP  hold 3 s: the sign makes its own WiFi "SPL-xxxxxx"; join it on a phone and pick the venue WiFi
//   BRIGHTNESS  press: steps through 4 brightness levels (remembered)
// The picture is turned upside down by default (the V3 case: the board on the right, USB-C at the top).
// Change it on the WiFi setup page or over USB: flip on / flip off.
// TEST PICTURE: hold BRIGHTNESS while it starts (or press RESET while holding it), or 'test' over USB.
//   Colours (red, green, blue, white) then the panel in 4 labelled strips. Press BRIGHTNESS to leave.
//   Started over USB (the Workshop's screen test), the buttons report 'BUTTON WIFI' / 'BUTTON BRIGHTNESS' instead
//   and 'test off' ends it.
#ifdef POCKETSPL_INTEGRATED
#define SIGN_VERSION "2.2.1"
#else
#define SIGN_VERSION "2.1.17"
#endif
const char FW_ID[] = "POCKETSPL-FW SIGN " SIGN_VERSION ";";

#include <WiFi.h>
#include <esp_rom_crc.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <StreamString.h>


#include <Preferences.h>
#include <Update.h>
#include <Adafruit_Protomatter.h>
#include <NetworkClientSecure.h>
#include "mbedtls/ecdsa.h"
#include "mbedtls/ecp.h"
#include "mbedtls/sha256.h"
struct AutoRel { String v, file, sha; long size = -1; };   // an approved update (up here so Arduino's own declarations see it)

// ---------- panel (Matrix Portal S3 pins, from Adafruit) ----------
uint8_t rgbPins[]  = {42, 41, 40, 38, 39, 37};
uint8_t addrPins[] = {45, 36, 48, 35, 21};
uint8_t rgbSwap[]  = {38, 39, 37, 42, 41, 40};   // fault finding: the top half's colours go out on the bottom half's wires
// Protomatter scans 32 addresses as 64 logical rows. Draw only into
// RGB1's half of its buffer, including for full-screen fills and rotation.
class VisiblePanel : public Adafruit_GFX {
  Adafruit_Protomatter* driver = nullptr;
  uint16_t* pixels = nullptr;
  uint32_t sampleAt = 0, refreshHz = 0;
public:
  VisiblePanel() : Adafruit_GFX(64, 32) {}
  bool start(Adafruit_Protomatter& panel, bool legacy) {
    if (!panel.getBuffer() || panel.width() != 64 || panel.height() != (legacy ? 32 : 64)) return false;
    memset(panel.getBuffer(), 0, 64 * panel.height() * sizeof(uint16_t));
    if (panel.begin() != PROTOMATTER_OK) return false;
    driver = &panel;
    driver->getFrameCount();
    sampleAt = millis();
    pixels = panel.getBuffer();
    return true;
  }
  void drawPixel(int16_t x, int16_t y, uint16_t color) override {
    if (!pixels || (uint16_t)x >= 64 || (uint16_t)y >= 32) return;
    unsigned index = y * 64 + x;
    pixels[rotation == 2 ? 2047 - index : index] = color;
  }
  void fillScreen(uint16_t color) override {
    if (pixels) for (int i = 0; i < 2048; ++i) pixels[i] = color;
  }
  uint16_t color565(uint8_t r, uint8_t g, uint8_t b) {
    return driver ? driver->color565(r, g, b) : 0;
  }
  // Count complete hardware scans, independent of application repaints.
  uint32_t sampleRefresh(uint32_t now) {
    const uint32_t elapsed = now - sampleAt;
    if (driver && elapsed >= 2000) {
      const uint32_t frames = driver->getFrameCount();
      refreshHz = (frames * 1000ULL + elapsed / 2) / elapsed;
      sampleAt = now;
    }
    return refreshHz;
  }
  void darkForUpdate() {
    // Clear both DMA buffers before flash writes can delay the row timer.
    if (!driver) return;
    fillScreen(0);
    driver->show();
    driver->show();
    cacheValid=false;
  }
  bool cacheValid=false;
  void show() {
    // Hardware keeps scanning the active buffer. Swap only on a visible change.
    static uint16_t previous[2048];

    if (!driver || (cacheValid && !memcmp(previous, pixels, sizeof(previous)))) return;
    memcpy(previous, pixels, sizeof(previous));
    driver->show();
    cacheValid = true;
  }
};
VisiblePanel matrix;
bool legacyPanel = false;
bool swapRun = false;                            // this start is the one-off "swap halves" test

const int BTN_UP = 6, BTN_DOWN = 7;            // WIFI SETUP, BRIGHTNESS (pressed = LOW)
char AP_NAME[11] = "SPL-000000";
String pairedId, signHost;
bool unlinked=false, productLocked=false;
String chipId();
bool signedBy(const String&,const String&);
bool validPair(const String& id) {
  if (id.length() != 12) return false;
  for (int i=0; i<12; ++i) if (!isxdigit((unsigned char)id[i])) return false;
  return true;
}
bool acceptsMeter(const String& id, const String& body) {
  if (!id.length()) return true;
  return validPair(id) && body.startsWith(String("{\"pair\":\"") + id + "\",");
}
const uint8_t BRI[4] = {60, 110, 170, 255};      // brightness levels (the panel stays well inside the 3 A supply)

Preferences prefs;
#include "UpdateTrial.h"                       // an update that doesn't start undoes itself
char joinedJob[9]="00000000";
bool saveError=false;
struct CableNetwork { char ssid[33],pass[65]; };

String wSsid, wPass, meterSet;                  // meterSet: blank = find the meter automatically, else its address
int bri = 2;
bool flipScreen = true;                         // V3 case: the panel is mounted upside down to the panel's own arrows
bool setupMode = false;
bool testMode = false, testUsb = false; uint32_t testFrom = 0, lastPaint = 0;
uint32_t upSince = 0; bool downWas = false;     // button state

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
// Limit decoded bytes even for chunked responses without Content-Length.
class SmallResponse : public StreamString {
public:
  size_t write(const uint8_t* data, size_t n) override {
    if (n > 4095 - length()) return 0;
    return StreamString::write(data, n);
  }
  size_t write(uint8_t c) override { return write(&c, 1); }
};

bool readSmallResponse(HTTPClient& client, String& out) {
  const int expected = client.getSize();
  if (expected == 0 || expected > 4095) return false;
  SmallResponse body;
  int received = client.writeToStream(&body);
  if (received <= 0 || (expected >= 0 && received != expected) ||
      body.length() != (size_t)received) return false;
  out = std::move(static_cast<String&>(body));
  return out.length() == (size_t)received;
}

bool wrongMeter = false, chooseMeter = false;
bool getLive(IPAddress ip, String& body, uint16_t timeout) {
  wrongMeter = false;
  http.setReuse(true); http.setTimeout(timeout); http.setConnectTimeout(timeout);
  String path = "/api/live?";
  if (pairedId.length()) {
    if (!validPair(pairedId)) return false;
    path = String("/api/signlive?pair=") + pairedId + "&";
  }
  path+="screen=1&";
  // Discovery never registers a screen or shares its update key.
  if (haveMeter) path += String("sign=") + serialNo + "&v=" SIGN_VERSION "&k=" + updKey;
  if (!http.begin(tcp, ip.toString(), 80, path)) return false;
  int code = http.GET();
  if (code==410 && haveMeter && ip==meterIp) {
    String reply;
    if (readSmallResponse(http,reply) && reply.startsWith("removed:") &&
        validPair(reply.substring(8)) && (!pairedId.length() || reply.substring(8)==pairedId)) {
      // A single persistent state keeps a removed screen out of automatic discovery.
      prefs.putString("pair","OFF");
      unlinked=true; pairedId=""; haveMeter=false;
      snprintf(updKey,sizeof(updKey),"%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random());
    }
  }
  bool ok = code == 200;
  if (ok) ok = readSmallResponse(http, body);
  wrongMeter = pairedId.length() && (code == 409 || (ok && !acceptsMeter(pairedId, body)));
  if (ok) ok = !wrongMeter && body.endsWith("}") && body.indexOf("\"amb\":") > 0 &&
               body.indexOf("\"red\":") > 0 && body.indexOf("\"now\":") > 0;
  if (!ok) tcp.stop();
  http.end();                                     // keeps the connection open for the next one (setReuse)
  return ok;
}

bool findMeter() {
  chooseMeter = false;
  String body;
  if (meterSet.length()) {                        // set by hand: an IP address or a name
    IPAddress ip;
    if (!ip.fromString(meterSet)) { String h = meterSet; h.replace(".local", ""); ip = MDNS.queryHost(h, 2000); }
    if (ip != IPAddress(0, 0, 0, 0) && getLive(ip, body, 2000)) { meterIp = ip; return true; }
    if (!pairedId.length()) return false; // a paired address is just a hint
  }
  int n = MDNS.queryService("http", "tcp");       // every web server on the network that announces itself
  IPAddress candidate(0, 0, 0, 0);
  const bool automatic = !pairedId.length();
  for (int i = 0; i < n; i++) {
    if (!MDNS.txt(i, "pocketspl").length()) continue;
    IPAddress ip = MDNS.address(i);
    if (ip == WiFi.localIP() || ip == IPAddress(0, 0, 0, 0)) continue;
    if (automatic) {
      if (candidate != IPAddress(0,0,0,0) && candidate != ip) {
        chooseMeter = true;
        return false;
      }
      candidate = ip;
    } else if (getLive(ip, body, 1000)) { meterIp = ip; return true; }
  }
  if (automatic && candidate != IPAddress(0,0,0,0) && getLive(candidate, body, 1500)) {
    meterIp = candidate; return true;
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
  const char* start = s.c_str() + i;
  char* end = nullptr;
  const float value = strtof(start, &end);
  ok = end != start && (*end == ',' || *end == '}') && __builtin_isfinite(value);
  return ok ? value : 0;
}
bool jTrue(const String& s, const char* key) { String k = String("\"") + key + "\":true"; return s.indexOf(k) >= 0; }

enum Show { S_START, S_WIFI, S_FIND, S_LEVEL, S_NOSIG, S_FAULT, S_STANDBY, S_PAIR };
Show show = S_START;
float displayDb = 0; uint32_t sampleTime = 0;
float level = 0; bool haveLevel = false;
float ambAt = 95, redAt = 98;
int held = -1; uint32_t heldAt = 0;               // colour shown, held at least 2 s so it doesn't flicker
uint32_t toastUntil = 0; char toast[12] = "";

void paint() {
  uint32_t now = millis();
  matrix.fillScreen(0);
  if (toast[0] && (uint32_t)(toastUntil - now) <= 1200U && now != toastUntil) { textLines(toast, nullptr, nullptr, cWhite()); matrix.show(); return; }
  toast[0] = 0;
  switch (show) {
    case S_START:   textLines("PocketSPL", "SIGN", nullptr, cWhite()); break;
    case S_WIFI:    textLines("JOINING", "WIFI", nullptr, cGrey()); break;
    case S_PAIR: textLines("PAIR METER", "TAP WIFI", "FOR CODE", cWhite()); break;
    case S_FIND:
      if (pairedId.length()) textLines("WAITING", "FOR METER", pairedId.substring(6).c_str(), cGrey());
      else textLines("FINDING", "METER", nullptr, cGrey());
      break;
    case S_NOSIG:   textLines("NO", "SIGNAL", nullptr, cGrey()); break;
    case S_FAULT:   textLines("CHECK", "MIC", nullptr, cGrey()); break;
    case S_STANDBY: break;                        // the venue's closed (meter in standby): the panel stays dark
    case S_LEVEL: {
      uint16_t c = held == 2 ? cRed() : held == 1 ? cAmber() : held == 0 ? cGreen() : cGrey();
      int v = haveLevel ? constrain((int)lroundf(displayDb), 0, 199) : -1;
      matrix.drawRect(0, 0, 64, 32, c);
      if (v >= 0) number(v, c); else dashes(c);
      break;
    }
  }
  matrix.show();
}

void takeReading(const String& b) {
  bool ok;
  if (jTrue(b, "fault")) { show = S_FAULT; held = -1; return; }
  if (jTrue(b, "standby")) { show = S_STANDBY; held = -1; return; }
  float a = jNum(b, "amb", ok);
  bool thresholds = ok;
  float r = jNum(b, "red", ok);
  if (!thresholds || !ok || a >= r) { show = S_NOSIG; held = -1; haveLevel = false; return; }
  ambAt = a; redAt = r;
  const bool fresh = show == S_LEVEL && haveLevel;
  level = jNum(b, "now", haveLevel);
  const uint32_t now = millis();
  const uint32_t elapsed = now - sampleTime;
  sampleTime = now;
  // Six equally weighted, unrounded readings. Keep the precision of the
  // meter feed (tenths) so an exact half cannot drift across rounding.
  static int samples[6]={}, sum=0, count=0, next=0;
  if (!haveLevel || !fresh || elapsed >= 500 || level >= displayDb + 2.0f) {
    sum=count=next=0;
  }
  if (haveLevel) {
    if (count==6) sum-=samples[next]; else ++count;
    samples[next]=(int)lroundf(fmaxf(-200.f,fminf(250.f,level))*10.f);
    sum+=samples[next]; next=(next+1)%6;
    displayDb=(float)sum/(10*count);
  } else displayDb=0;
  const int st = !haveLevel ? -1 : level >= redAt ? 2 : level >= ambAt ? 1 : 0;
  // Use the unfiltered reading for colours. Only delay a downward transition.
  if (!fresh || !haveLevel || st >= held || now - heldAt > 2000) {
    held = st;
    heldAt = now;
  }
  show = S_LEVEL;
}

// ---------- WiFi setup (its own WiFi + a page to pick the venue WiFi) ----------
String htmlEsc(const String& s) {
  String o; for (char c : s) { if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '&') o += "&amp;"; else if (c == '"') o += "&quot;"; else if (c == 39) o += "&#39;"; else o += c; }
  return o;
}
String scanOptions;
char setupToken[17];
bool apReady = false;
void setupPage() {
  String p = F("<!DOCTYPE html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>PocketSPL sign</title><style>body{font-family:-apple-system,Arial,sans-serif;max-width:420px;margin:20px auto;padding:0 16px;background:#111;color:#eee}"
    "h1{font-size:22px}label{display:block;margin:14px 0 4px;font-weight:600}input,select{width:100%;padding:10px;font-size:16px;box-sizing:border-box;border-radius:8px;border:1px solid #555;background:#222;color:#eee}"
    "button{margin-top:20px;width:100%;padding:14px;font-size:17px;font-weight:700;border:0;border-radius:8px;background:#0b8a3a;color:#fff}.n{color:#999;font-size:14px}</style></head><body>"
    "<h1>PocketSPL stage sign</h1><p class=n>Version " SIGN_VERSION ". Pick the venue WiFi the meter is on.</p><form method=post action=/save>"
    "<label>WiFi network</label><select name=pick onchange=\"document.getElementById('s').value=this.value\"><option value=''>Choose...</option>");
  p += scanOptions;
  p += "</select><input type=hidden name=token value=";
  p += setupToken;
  p += ">";
  p += F("<label>or type its name</label><input id=s name=ssid value='");
  p += htmlEsc(wSsid);
  p += F("'><label>WiFi password</label><input name=pass type=password placeholder='(unchanged if left blank)'>"
         "<h2>Display connection</h2><p>This screen: ");
  p += htmlEsc(serialNo) + " (" + AP_NAME + ")</p>";
  if(productLocked) p+=F("<p>PS-1S uses a cable for readings. WiFi is for software updates.</p>");
  else {
  if(unlinked) p += F("<p>This screen was removed. Save WiFi with the ID blank, then tap WIFI to pair by code.</p>");
  p += F("<label>Meter pairing ID</label><input name=pair autocomplete=off autocapitalize=characters placeholder='12 characters' value='");
  p += htmlEsc(pairedId);
  p += F("'><p class=n>For one-phone pairing, leave this blank on first setup. Save and restart, then tap WIFI once and enter the code in the meter app under Settings &gt; Software &gt; Stage signs. Existing pairings stay in place until changed.</p>");
  if (pairedId.length()) p += F("<label><input style='width:auto' type=checkbox name=unpair value=1> Allow clearing this pairing if the ID is blank</label>");
  p += F("<label>Meter address (optional)</label><input name=meter placeholder='Leave blank for discovery' value='");
  p += htmlEsc(meterSet);
  p += F("'><p class=n>Leave blank to follow IP changes. An address can help on networks that block discovery.</p>");
  }
  p += F("<label style='display:flex;gap:10px;align-items:center;font-weight:600'><input type=checkbox name=flip value=1 style='width:auto'");
  if (flipScreen) p += F(" checked");
  p += F("> Turn the picture upside down</label><p class=n>Leave this ticked for the PocketSPL case (USB-C at the top). "
         "Untick it if the numbers show upside down.</p><button>Save and restart</button></form></body></html>");
  web.send(200, "text/html", p);
}
void savePage() {
  if (web.arg("token") != setupToken) { web.send(403, "text/plain", "Reload setup"); return; }
  String s = web.arg("ssid");
  if (s.length() > 32 || web.arg("pass").length() > 64) { web.send(400, "text/plain", "Invalid WiFi details"); return; }
  if (!s.length()) { web.send(200, "text/html", "<meta name=viewport content='width=device-width'><p>Pick or type a WiFi name. <a href=/>Back</a>"); return; }
  if (productLocked && (web.hasArg("pair") || web.hasArg("unpair") || web.hasArg("meter"))) {
    web.send(403,"text/plain","Pairing locked");return;
  }
  if (!productLocked) {
  String id = web.arg("pair"); id.trim(); id.toUpperCase();
  if (!web.hasArg("pair") || (id.length() && !validPair(id)) ||
      (!id.length() && pairedId.length() && web.arg("unpair") != "1")) {
    web.send(400,"text/plain","Enter the 12-character meter pairing ID or confirm clearing the pairing."); return;
  }
  if (unlinked && id.length()) {
    web.send(400,"text/plain","Use the six-digit code to pair this removed screen. Leave the manual ID blank when changing WiFi."); return;
  }
  if (id != pairedId) {
    if (id.length()) prefs.putString("pair",id);
    else prefs.remove("pair");
    if (prefs.getString("pair","") != id) { web.send(500,"text/plain","Pairing could not be saved."); return; }
  }
  }
  if(productLocked && !web.arg("pass").length() && s==wSsid)prefs.putString("pass",wPass);
  prefs.putString("ssid", s);
  if (web.arg("pass").length() || s != wSsid) prefs.putString("pass", web.arg("pass"));
  if(productLocked)prefs.remove("cableNet");
  String m = web.arg("meter"); m.trim(); prefs.putString("meter", m);
  prefs.putBool("flip", web.arg("flip") == "1");
  web.send(200, "text/html", "<meta name=viewport content='width=device-width'><body style='font-family:Arial;background:#111;color:#eee;padding:20px'>"
                             "<h2>Saved</h2><p>The sign is restarting and joining " + htmlEsc(s) + ". You can close this page.");
  delay(800); ESP.restart();
}
void startPortal() {
  if (!WiFi.softAP(AP_NAME)) return;
  apReady = true;
  dns.start(53, "*", WiFi.softAPIP());
  web.on("/", setupPage);
  web.on("/save", HTTP_POST, savePage);
  web.onNotFound([]() { web.sendHeader("Location", "http://192.168.4.1/"); web.send(302, "text/plain", ""); });   // phones open the page by themselves
  web.begin();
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
  WiFi.scanDelete();
  snprintf(setupToken, sizeof(setupToken), "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
  startPortal();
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
// Signed Workshop service command. Only Workshop can switch the display input.
bool productService(const String& cmd) {
  static String challenge;
  static uint32_t started=0;
  if (cmd=="product nonce") {
    char random[33];
    for(int i=0;i<4;i++) snprintf(random+8*i,9,"%08lx",(unsigned long)esp_random());
    challenge=random; started=millis();
    Serial.printf("Product %s %s %s\n",chipId().c_str(),challenge.c_str(),productLocked?"BUILTIN":"NETWORK");
    return true;
  }
  if (!cmd.startsWith("product set ")) return false;
  String target=cmd.substring(12,19), once=challenge; challenge="";
  bool ok=once.length()==32 && millis()-started<60000 && cmd.length()>20 && cmd[19]==' ' &&
          (target=="BUILTIN" || target=="NETWORK");
  if (ok) ok=signedBy(String("PocketSPL|PRODUCT|")+chipId()+"|"+once+"|"+target,cmd.substring(20));
  if (ok) {
    bool integrated=target=="BUILTIN";
#ifdef POCKETSPL_INTEGRATED
    if(!integrated){Serial.println("Product refused");return true;}
#endif
    ok=prefs.putBool("builtIn",integrated)==1 && prefs.getBool("builtIn",!integrated)==integrated;
  }
  Serial.println(ok?"Product saved":"Product refused");
  if (ok) { delay(350); ESP.restart(); }
  return true;
}
#ifdef POCKETSPL_INTEGRATED
#include "service.h"
#endif
String cmdBuf;
void command(String s) {
  s.trim();
  if (productService(s)) return;
  if (s == "info") {
#ifdef POCKETSPL_INTEGRATED
    Serial.println("Firmware family PS-1S");
#else
    Serial.println("Firmware family STANDARD");
#endif
    Serial.println(productLocked?"Display input BUILTIN":"Display input NETWORK");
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
    prefs.remove("cableNet"); prefs.remove("ssid"); prefs.remove("pass"); prefs.remove("meter"); prefs.putBool("setup", true);
    Serial.println("WiFi reset to setup. Pairing retained. Restarting.");
    delay(300); ESP.restart();
  }
  if (s == "scan 16" || s == "scan 32") {
    if (!prefs.putBool("legacy16", s == "scan 16")) { Serial.println("Panel setting failed"); return; }
    Serial.println("Panel scan saved. Restarting.");
    delay(300); ESP.restart();
    return;
  }
  if (s == "flip on" || s == "flip off") {          // turn the picture upside down (on) or back the panel's own way (off)
    flipScreen = s == "flip on"; prefs.putBool("flip", flipScreen); matrix.setRotation(flipScreen ? 2 : 0);
    Serial.printf("Picture %s\n", flipScreen ? "upside down (PocketSPL case)" : "the panel's own way up");
    return;
  }
  if (s == "test") {
    testMode = true; testUsb = true; testFrom = millis(); upSince = 0;
    downWas = digitalRead(BTN_DOWN) == LOW;
    Serial.println("Test picture on. Press WIFI SETUP and BRIGHTNESS; 'test off' to finish.");
    return;
  }
  if (s == "test off") {
    testMode = false; testUsb = false; upSince = 0; downWas = digitalRead(BTN_DOWN) == LOW;
    matrix.fillScreen(0); matrix.show(); lastPaint = 0;
    Serial.println("Test picture off.");
    return;
  }
  if (s == "swap test") {                         // restart once with the halves' colour wires swapped, into the test picture
    prefs.putBool("swapOnce", true);
    Serial.println("Swap halves test: restarting into the test picture with the two halves' wires swapped.");
    delay(300); ESP.restart();
  }
  if (s == "status") {
    Serial.println(productLocked?"Input PS-1S cable":"Input WiFi");
    Serial.printf("Sign %s v%s\n", serialNo.c_str(), SIGN_VERSION);
    if (setupMode) Serial.printf("WiFi setup: join %s on a phone\n", AP_NAME);
    else Serial.printf("WiFi %s: %s %s\n", wSsid.c_str(), WiFi.status() == WL_CONNECTED ? "connected" : "not connected",
                       WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString().c_str() : "");
    Serial.printf("Meter %s\n", haveMeter ? meterIp.toString().c_str() : (meterSet.length() ? ("not found at " + meterSet).c_str() : "not found yet"));
    if (show == S_LEVEL && haveLevel) Serial.printf("Level %.1f (amber %.0f, red %.0f)\n", level, ambAt, redAt);
    Serial.printf("Brightness %d/4\n", bri + 1);
    Serial.printf("Panel refresh %lu Hz (0 while sampling or stopped)\n", (unsigned long)matrix.sampleRefresh(millis()));
    Serial.printf("Panel scan 1/%d\n", legacyPanel ? 16 : 32);
    Serial.printf("Picture %s\n", flipScreen ? "flipped" : "not flipped");
    return;
  }
  if (s == "help" || s.length()) Serial.println("Commands: info, status, sn 0003, sn auto, wifi reset, scan 16, scan 32, flip on, flip off, test, test off, swap test");
}
void serialIn() {
  while (Serial.available()) {
    char c = Serial.read();
#ifdef POCKETSPL_INTEGRATED
    if (c == '\n' || c == '\r') { if (cmdBuf.length()) { if(cmdBuf.startsWith("!!")) Service::usb(cmdBuf,productLocked&&!setupMode&&!testMode);else command(cmdBuf); cmdBuf = ""; } }
    else if (cmdBuf.length() < (cmdBuf.startsWith("!!")?440:160)) cmdBuf += c;
#else
    if (c == '\n' || c == '\r') { if (cmdBuf.length()) { command(cmdBuf); cmdBuf = ""; } }
    else if (cmdBuf.length() < 160) cmdBuf += c;
#endif
  }
}

// ---------- software updates, sent by the phone from the meter's Software page ----------
#include "ImageRoute.h"
static ImageRoute imageRoute;
bool updating = false, updOk = false, updSawId = false; String updErr; size_t updGot = 0, updTotal = 0; uint32_t updAt = 0;
// Use a bounded sliding window for arbitrary binary chunk boundaries.
struct SignTag {
  uint8_t tail[sizeof("POCKETSPL-FW SIGN ") - 1] = {};
  bool feed(const uint8_t* data, size_t count) {
    for (size_t i = 0; i < count; ++i) {
      memmove(tail, tail + 1, sizeof(tail) - 1);
      tail[sizeof(tail) - 1] = data[i];
      if (data[i] == ' ' && !memcmp(tail, "POCKETSPL-FW SIGN ", sizeof(tail))) return true;
    }
    return false;
  }
};
SignTag uploadTag;
void cors() { web.sendHeader("Access-Control-Allow-Origin", "*"); web.sendHeader("Access-Control-Allow-Headers", "*"); web.sendHeader("Cache-Control", "no-store"); }
void updPaint() { matrix.darkForUpdate(); }
// Both shipping upload clients supply the blob length.
size_t firmwareLength(const String& value) {
  if (!value.length() || value.length() > 7) return 0;
  size_t result = 0;
  for (size_t i = 0; i < value.length(); ++i) {
    char c = value[i];
    if (c < '0' || c > '9') return 0;
    result = result * 10 + (c - '0');
  }
  return result;
}
bool validVer(const String&);
int verCmp(const String&,const String&);
// Every sign requires the same signed Workshop approval for phone and unattended updates.
static mbedtls_sha256_context phoneHash;
static bool phoneHashLive=false;
static String approvedDigest;
static void closePhoneHash(){
  if(phoneHashLive)mbedtls_sha256_free(&phoneHash);
  phoneHashLive=false;
}
static bool beginPhoneHash(){
  closePhoneHash();
  String v=web.arg("release"), h=web.arg("digest"), sig=web.arg("approval");
  if(!validVer(v) || verCmp(v,SIGN_VERSION)<=0 || h.length()!=64 || sig.length()!=86)return false;
  for(char c:h)if(!isxdigit((unsigned char)c))return false;
  if(!signedBy(String("PocketSPL|SIGN|")+v+"|"+String((unsigned long)updTotal)+"|"+h,sig))return false;
  approvedDigest=h;
  mbedtls_sha256_init(&phoneHash);
  phoneHashLive=true;
  if(mbedtls_sha256_starts(&phoneHash,0)!=0){closePhoneHash();return false;}
  return true;
}
static bool finishPhoneHash(){
  uint8_t digest[32];
  bool ok=phoneHashLive && mbedtls_sha256_finish(&phoneHash,digest)==0;
  closePhoneHash();
  if(!ok)return false;
  char hex[65];
  for(int i=0;i<32;i++)snprintf(hex+2*i,3,"%02x",digest[i]);
  return approvedDigest.equalsIgnoreCase(hex);
}
void updUpload() {
  HTTPUpload& up = web.upload();
  if (up.status == UPLOAD_FILE_START) {
    updating = true; updOk = false; updSawId = false; updErr = ""; updGot = 0; imageRoute.reset();uploadTag = SignTag{}; updAt = millis();
    updTotal = firmwareLength(web.arg("size"));
    // Only the meter's Software page knows this sign's key (and only gives it out when its settings are unlocked),
    // so another device on the venue WiFi can't load its own software onto the sign.
    if (web.arg("k") != updKey) updErr = "Locked. Update the sign from the meter's Software page.";
    else if (!updTotal) updErr = "Invalid firmware size.";
    else if (!beginPhoneHash()) updErr="A newer Workshop-approved release is required.";
    else if (!Update.begin(updTotal)) updErr = String("Couldn't start: ") + Update.errorString();
    if (updErr.length()) updating = false; else updPaint();
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!updating || updErr.length()) return;
    if (updGot == 0 && up.currentSize && up.buf[0] != 0xE9) { updErr = "That isn't stage sign software."; Update.abort(); return; }
    if (updGot>updTotal || up.currentSize>updTotal-updGot || (!phoneHashLive || mbedtls_sha256_update(&phoneHash,up.buf,up.currentSize)!=0)) {
      Update.abort();closePhoneHash();updErr="Invalid upload data.";updating=false;return;
    }
    imageRoute.feed(up.buf, up.currentSize);
    if (!updSawId) updSawId = uploadTag.feed(up.buf, up.currentSize);
    if (Update.write(up.buf, up.currentSize) != up.currentSize) { updErr = String("Write failed: ") + Update.errorString(); Update.abort(); return; }
    updGot += up.currentSize;
    updAt = millis();
  } else if (up.status == UPLOAD_FILE_END) {
    if (!updating || updErr.length()) return;
    if (updGot != updTotal) { Update.abort(); updErr = "Incomplete upload."; return; }
    if (!updSawId) { updErr = "That isn't stage sign software."; Update.abort(); return; }
    if(!imageRoute.accepts('S',productLocked)){Update.abort();closePhoneHash();updErr="Wrong display family. Check the product model.";return;}
    if(!finishPhoneHash()){Update.abort();updErr="File does not match Workshop approval.";return;}
    if (Update.end()) { updOk = true; updateTried(web.arg("release")); } else updErr = String("Couldn't finish: ") + Update.errorString();
  } else if (up.status == UPLOAD_FILE_ABORTED) { updating = updOk = false; Update.abort(); updErr = "The upload stopped part way. Nothing was changed."; }
}
void updDone() {
  closePhoneHash();
  cors();
  if (updOk) {
    web.send(200, "application/json", "{\"ok\":true}");
    // Keep the panel dark through reboot.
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
// (upSince and downWas are declared near the top: the USB test command uses them too)
// ---------- test picture: every LED in each colour, then the panel in 4 labelled strips of 8 rows ----------
void drawTest(uint32_t now) {
  uint32_t t = (now - testFrom) / 1500 % 6;
  const uint16_t K[4] = {matrix.color565(90, 0, 0), matrix.color565(0, 90, 0), matrix.color565(0, 0, 90), matrix.color565(70, 70, 70)};
  matrix.fillScreen(0);
  if (t < 4) matrix.fillScreen(K[t]);                       // whole panel one colour (kept dim: well inside the supply)
  else {
    const char* LBL[4] = {"1 TOP", "2", "3", "4 BOTTOM"};
    const uint16_t C[4] = {matrix.color565(255, 0, 0), matrix.color565(0, 255, 0), matrix.color565(60, 60, 255), matrix.color565(255, 255, 255)};
    matrix.setTextSize(1); matrix.setTextWrap(false);
    for (int i = 0; i < 4; i++) {
      matrix.drawFastHLine(0, i * 8 + 7, 64, matrix.color565(40, 40, 40));   // a dim line under each strip
      matrix.setTextColor(C[i]); matrix.setCursor(2, i * 8); matrix.print(LBL[i]);
      matrix.fillRect(56, i * 8, 7, 7, C[i]);                // a solid block at the right end of each strip
    }
    matrix.drawFastVLine(0, 0, 32, matrix.color565(40, 40, 40));          // left and right edges
    matrix.drawFastVLine(63, 0, 32, matrix.color565(40, 40, 40));
  }
  matrix.show();
}

// Tap WIFI to open one local pairing window. Never put the digits into discovery.
bool pairOpen=false;
uint32_t pairAt=0, pairPoll=0;
uint8_t pairAttempts=0, pairCount=0, pairIndex=0;
char screenCode[7], tickets[6][33];
IPAddress pairIPs[6];

bool codeAllowed(uint32_t elapsed, unsigned failures, const String& entered, const String& actual) {
  return elapsed<90000U && failures<3 && entered.length()==6 && entered==actual;
}
void pairDisplay() {
  matrix.fillScreen(0);
  textLines(serialNo.substring(serialNo.startsWith("SIGN-") ? 5 : 0).c_str(),
            screenCode, "PAIR CODE", cWhite());
  matrix.show();
}
void pairCandidate(IPAddress ip) {
  if (pairCount>=6 || ip==IPAddress(0,0,0,0) || ip==WiFi.localIP()) return;
  for(int i=0;i<pairCount;++i) if(pairIPs[i]==ip)return;
  for(int n=0;n<4;++n) snprintf(tickets[pairCount]+8*n,9,"%08lx",(unsigned long)esp_random());
  pairIPs[pairCount++]=ip;
}
void discoverInvites() {
  int n=MDNS.queryService("http","tcp");
  for(int i=0;i<n;++i) if(MDNS.txt(i,"pocketspl").length()) pairCandidate(MDNS.address(i));
  if(WiFi.gatewayIP()==IPAddress(192,168,4,1)) pairCandidate(WiFi.gatewayIP());
}
void closePair(const char* reason) {
  pairOpen=false; screenCode[0]=0; memset(tickets,0,sizeof(tickets));
  snprintf(toast,sizeof(toast),"%s",reason);
  toastUntil=millis()+1200;
  haveMeter=false; haveLevel=false; held=-1; lastFindAt=0; show=S_FIND;
  paint();
}
void startPair() {
  if (productLocked) return;
  if(WiFi.status()!=WL_CONNECTED){show=S_WIFI;paint();return;}
  pairCount=pairAttempts=pairIndex=0; pairOpen=true;pairAt=millis();pairPoll=pairAt-500;
  snprintf(screenCode,sizeof(screenCode),"%06lu",(unsigned long)(esp_random()%1000000UL));
  pairDisplay();
  if(haveMeter)pairCandidate(meterIp);
  IPAddress manual; if(meterSet.length() && manual.fromString(meterSet)) pairCandidate(manual);
  tcp.stop();haveMeter=false;
  discoverInvites();
}
String postInvite(unsigned i,const char *result) {
  WiFiClient client; HTTPClient h; h.setReuse(false); h.setConnectTimeout(500); h.setTimeout(800);
  if(!h.begin(client,pairIPs[i].toString(),80,"/api/signinvite"))return "";
  h.addHeader("Content-Type","application/x-www-form-urlencoded");
  String body;
  int status=h.POST(String("sn=")+serialNo+"&ticket="+tickets[i]+"&result="+result);
  if(status!=200 || !readSmallResponse(h,body))body="";
  h.end();return body;
}
void servicePair(){
  uint32_t now=millis();
  if(now-pairAt>=90000U || WiFi.status()!=WL_CONNECTED){closePair("EXPIRED");return;}
  if(now-pairPoll<(pairCount ? 450U : 4000U))return;
  pairPoll=now;
  if(!pairCount){discoverInvites();return;}
  unsigned i=pairIndex++%pairCount;
  String reply=postInvite(i,"");
  if(reply.length()!=19 || reply[12]!=':' || !validPair(reply.substring(0,12)))return;
  if(millis()-pairAt>=90000U){closePair("EXPIRED");return;}
  if(!codeAllowed(millis()-pairAt,pairAttempts,reply.substring(13),screenCode)){
    ++pairAttempts;
    postInvite(i,pairAttempts>=3?"locked":"wrong");
    if(pairAttempts>=3)closePair("TRY AGAIN");
    return;
  }
  String target=reply.substring(0,12), previous=pairedId, sample;
  pairedId=target;
  bool verified=getLive(pairIPs[i],sample,1000);
  tcp.stop();
  if(!verified || millis()-pairAt>=90000U ||
     (target!=previous && prefs.putString("pair",target)!=target.length())){
    pairedId=previous; postInvite(i,"failed"); closePair("FAILED"); return;
  }
  unlinked=false; meterSet="";prefs.remove("meter");
  snprintf(updKey,sizeof(updKey),"%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random());
  postInvite(i,"paired");
  closePair("PAIRED");
  meterIp=pairIPs[i]; haveMeter=true; fails=0; lastGoodAt=millis();
}

// Remember a complete tap even while a blocking mDNS search is in progress.
volatile uint32_t wifiDownUs=0, wifiTapUs=0;
void ARDUINO_ISR_ATTR wifiEdge() {
  const uint32_t at=micros();
  if (!digitalRead(BTN_UP)) { if (!wifiDownUs) wifiDownUs=at; }
  else {
    const uint32_t duration=at-wifiDownUs;
    if (wifiDownUs && duration>=40000U && duration<1500000U) wifiTapUs=at;
    wifiDownUs=0;
  }
}
void buttons() {
  uint32_t now = millis();
  bool up = digitalRead(BTN_UP) == LOW, down = digitalRead(BTN_DOWN) == LOW;
  if (testMode) {
    wifiTapUs=0;
    if (testUsb) {                                  // the Workshop's screen test: report each button press
      if (up && !upSince) Serial.println("BUTTON WIFI");
      if (down && !downWas) Serial.println("BUTTON BRIGHTNESS");
      upSince = up ? (upSince ? upSince : now) : 0;
    } else if (down && !downWas && now - testFrom > 1500) ESP.restart();   // started with the button: BRIGHTNESS leaves
    downWas = down; return;
  }
  if (up) { if (!upSince) upSince = now; if (!setupMode && now - upSince > 3000) { prefs.putBool("setup", true); ESP.restart(); } }
  else upSince=0;
  static uint32_t handled=0;
  const uint32_t tap=wifiTapUs;
  if (!up && tap && tap!=handled) {
    handled=tap;
    if (!setupMode && !updating && micros()-tap<7000000U) {
      if (pairOpen) closePair("CANCELLED"); else startPair();
    }
  }
  if (pairOpen) { downWas=down; return; }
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
  productLocked=prefs.getBool("builtIn",prefs.isKey("builtIn"));
  pairedId = prefs.getString("pair", "");
  if (pairedId=="OFF") { unlinked=true; pairedId=""; }
  else if (!pairedId.length() && prefs.isKey("pair")) pairedId = "INVALID"; // never auto-select on a failed read
  snprintf(AP_NAME, sizeof(AP_NAME), "SPL-%06lX", (unsigned long)((ESP.getEfuseMac() >> 24) & 0xFFFFFF));
  signHost = "pocketspl-sign-" + chipId(); signHost.toLowerCase();
  wSsid = prefs.getString("ssid", ""); wPass = prefs.getString("pass", ""); meterSet = prefs.getString("meter", "");
  if(productLocked){
    CableNetwork net{};
    if(prefs.getBytesLength("cableNet")==sizeof(net) && prefs.getBytes("cableNet",&net,sizeof(net))==sizeof(net)
       && net.ssid[0] && !net.ssid[32] && !net.pass[64]){
      wSsid=net.ssid;wPass=net.pass;
    }
  }
  if (productLocked) {meterSet="";pairedId="";unlinked=false;}
  bri = constrain(prefs.getUChar("bri", 2), 0, 3);
  flipScreen = prefs.getBool("flip", true);
  serialNo = makeSerial();
  swapRun = prefs.getBool("swapOnce", false); prefs.remove("swapOnce");   // one start only: the next restart is normal again
  legacyPanel = prefs.getBool("legacy16", false);
  // 15 weighted time units instead of 63 on the revised panel.
  // Keep the original 1/16 panel timing and colour resolution.
  static Adafruit_Protomatter panel(64, legacyPanel ? 6 : 4, 1, swapRun ? rgbSwap : rgbPins,
                                    legacyPanel ? 4 : 5, addrPins, 2, 47, 14, true);
  if (!matrix.start(panel, legacyPanel)) Serial.println("Panel didn't start. USB and network remain available.");
  else Serial.printf("Panel 64x%d, visible 64x32, heap %lu bytes\n", panel.height(), (unsigned long)ESP.getFreeHeap());
  matrix.setRotation(flipScreen ? 2 : 0);
  if (swapRun) { testMode = true; testFrom = millis(); downWas = digitalRead(BTN_DOWN) == LOW; Serial.println("Swap halves test picture (press BRIGHTNESS to go back to normal)"); }
  else if (digitalRead(BTN_DOWN) == LOW) { testMode = true; testFrom = millis(); downWas = true; Serial.println("Test picture (press BRIGHTNESS to leave)"); }
  paint();
  Serial.println(FW_ID);
  if (updateTrialStart(SIGN_VERSION)) Serial.println("v" + badUpdate + " didn't start properly, went back to v" SIGN_VERSION);
  bool wantSetup = prefs.getBool("setup", false) || (!productLocked && !wSsid.length()) || digitalRead(BTN_UP) == LOW;
  prefs.remove("setup");
  if (wantSetup) { startSetup(); return; }
  attachInterrupt(BTN_UP, wifiEdge, CHANGE);
  WiFi.mode(WIFI_STA); WiFi.setHostname(signHost.c_str()); WiFi.setAutoReconnect(true); WiFi.setSleep(false);
  if(wSsid.length()) WiFi.begin(wSsid.c_str(), wPass.c_str());
  startWeb();
  show = S_WIFI;
}

bool mdnsUp = false;
uint32_t lastPoll = 0;
// ---------- automatic updates (approved in the Workshop, signed with the PocketSPL key) ----------
// The meter says when it's a good time ("au" in its live reading: automatic updates on, venue closed, quiet). Then
// the sign fetches auto.json from the public repo's "auto" branch, checks the signature for the sign's file, and if
// it's newer downloads it straight into the spare slot. The file's size and SHA-256 must match the signed ones (and
// it must be stage sign software) before the sign switches to it. Anything wrong: nothing changes.
#ifdef POCKETSPL_INTEGRATED
#define AUTO_BASE "https://raw.githubusercontent.com/Overdrive-Studios/pocketspl/auto/ps1s/"
#else
#define AUTO_BASE "https://raw.githubusercontent.com/Overdrive-Studios/pocketspl/auto/"
#endif
static const uint8_t LIC_PUB[65] = { 0x04, 0x01, 0x85, 0x62, 0x5e, 0x91, 0x6f, 0x7e, 0x80, 0xed, 0xbb, 0xc3, 0x3c, 0x95, 0x34, 0x99, 0x46, 0xcc, 0x50, 0xcf, 0x6d, 0x45, 0xe1, 0x90, 0xfc, 0x3c, 0x7c, 0xaf, 0xf6, 0xaf, 0xbf, 0x56, 0x10, 0x27, 0x49, 0x95, 0x62, 0x1c, 0x5d, 0x98, 0xfa, 0x0c, 0xee, 0xd0, 0x2e, 0x7a, 0xde, 0xf1, 0x56, 0xa2, 0x5c, 0x65, 0x32, 0xcc, 0x1f, 0xf8, 0x92, 0x6f, 0x30, 0x42, 0x53, 0x48, 0xd8, 0xb9, 0xf5 };
static const uint8_t LIC_PUB2[65] = { 0x04, 0x4e, 0x0a, 0xa4, 0x7e, 0x74, 0xc5, 0x39, 0x9a, 0xda, 0x64, 0x14, 0xa3, 0x27, 0x0d, 0x73, 0x56, 0xe5, 0xa6, 0x96, 0xb0, 0x42, 0x5f, 0x17, 0xb7, 0x55, 0x74, 0xe2, 0x8a, 0xf6, 0x6b, 0x6e, 0x93, 0xcb, 0x87, 0xb0, 0xca, 0x0e, 0x89, 0xe6, 0x42, 0xe2, 0x36, 0xe5, 0x06, 0xb0, 0x9d, 0x2c, 0xfa, 0x12, 0xe0, 0x5a, 0xfb, 0x8c, 0x4e, 0xf1, 0xcb, 0x4b, 0x6f, 0x84, 0x6e, 0x99, 0x73, 0xfe, 0xaa };   // second licence key (Dec 2026): codes from either key are valid
int b64urlDecode(const String& in, uint8_t* out, int max) {
  int n = 0; uint32_t acc = 0; int bits = 0;
  for (unsigned i = 0; i < in.length(); i++) {
    char c = in[i]; int v;
    if (c >= 'A' && c <= 'Z') v = c - 'A'; else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
    else if (c >= '0' && c <= '9') v = c - '0' + 52; else if (c == '-' || c == '+') v = 62; else if (c == '_' || c == '/') v = 63;
    else if (c == '=' || c == ' ' || c == '\n' || c == '\r') continue; else return -1;
    acc = (acc << 6) | v; bits += 6;
    if (bits >= 8) { bits -= 8; if (n >= max) return -1; out[n++] = (acc >> bits) & 0xFF; }
  }
  return n;
}
bool signedBy(const String& msg, const String& code) {   // a P-256 signature of msg from one of the PocketSPL keys
  uint8_t sig[64];
  if (b64urlDecode(code, sig, 64) != 64) return false;
  uint8_t h[32];
  if (mbedtls_sha256((const unsigned char*)msg.c_str(), msg.length(), h, 0) != 0) return false;
  mbedtls_ecp_group grp; mbedtls_ecp_point Q; mbedtls_mpi r, s;
  mbedtls_ecp_group_init(&grp); mbedtls_ecp_point_init(&Q); mbedtls_mpi_init(&r); mbedtls_mpi_init(&s);
  bool ok = false;
  if (mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_SECP256R1) == 0
      && mbedtls_mpi_read_binary(&r, sig, 32) == 0 && mbedtls_mpi_read_binary(&s, sig + 32, 32) == 0) {
    const uint8_t* keys[2] = {LIC_PUB, LIC_PUB2};
    for (int k = 0; k < 2 && !ok; k++)
      ok = mbedtls_ecp_point_read_binary(&grp, &Q, keys[k], 65) == 0 && mbedtls_ecdsa_verify(&grp, h, 32, &Q, &r, &s) == 0;
  }
  mbedtls_mpi_free(&r); mbedtls_mpi_free(&s); mbedtls_ecp_point_free(&Q); mbedtls_ecp_group_free(&grp);
  return ok;
}
int jVal(const String& j, const char* key) {             // where the value of "key" starts in a flat JSON object, -1 = none
  String k = String("\"") + key + "\""; int a = j.indexOf(k); if (a < 0) return -1;
  a += k.length(); while (a < (int)j.length() && (j[a] == ' ' || j[a] == '\t' || j[a] == '\r' || j[a] == '\n')) a++;
  if (a >= (int)j.length() || j[a] != ':') return -1;
  a++; while (a < (int)j.length() && (j[a] == ' ' || j[a] == '\t' || j[a] == '\r' || j[a] == '\n')) a++;
  return a;
}
String jStr(const String& j, const char* key) {
  int a = jVal(j, key); if (a < 0 || j[a] != '"') return "";
  int b = j.indexOf('"', a + 1); return b > a ? j.substring(a + 1, b) : String("");
}
long jLong(const String& j, const char* key) { int a = jVal(j, key); return a < 0 ? -1 : j.substring(a).toInt(); }
int verCmp(const String& a, const String& b) {
  int x[3] = {0, 0, 0}, y[3] = {0, 0, 0};
  sscanf(a.c_str(), "%d.%d.%d", &x[0], &x[1], &x[2]); sscanf(b.c_str(), "%d.%d.%d", &y[0], &y[1], &y[2]);
  for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] > y[i] ? 1 : -1;
  return 0;
}
bool validVer(const String& v) {
  if (v.length() < 1 || v.length() > 11) return false;
  for (unsigned i = 0; i < v.length(); i++) if (!(v[i] == '.' || (v[i] >= '0' && v[i] <= '9'))) return false;
  return true;
}
AutoRel autoParse(const String& j) {
  AutoRel r; String v = jStr(j, "vs"), f = jStr(j, "fs"), h = jStr(j, "hs"), g = jStr(j, "gs"); long n = jLong(j, "ss");
  if (!validVer(v) || h.length() != 64 || n < 100000 || n > 4000000 || !f.length()) return r;
  for (unsigned i = 0; i < f.length(); i++) { char c = f[i]; if (!(isalnum((unsigned char)c) || c == '-' || c == '.' || c == '_')) return r; }
  if (!signedBy(String("PocketSPL|SIGN|") + v + "|" + n + "|" + h, g)) return r;
  r.v = v; r.file = f; r.sha = h; r.size = n; return r;
}
uint32_t autoTriedAt = 0; String autoLast;
bool autoGet(const String& url, String& out) {
  NetworkClientSecure c; c.useBuiltinCACertBundle(); HTTPClient h; h.setTimeout(10000);
  if (!h.begin(c, url)) return false;
  bool ok = h.GET() == 200 && readSmallResponse(h, out);
  h.end(); return ok;
}
void autoUpdate() {                                // called when the meter says now's a good time
  if (autoTriedAt && millis() - autoTriedAt < 6UL * 3600000) return;   // at most every 6 hours
  autoTriedAt = millis() | 1;
  String j; if (!autoGet(String(AUTO_BASE) + "auto.json", j)) return;
  AutoRel r = autoParse(j);
  if (!r.v.length()) { autoLast = "approved update didn't check out"; return; }
  if (verCmp(r.v, SIGN_VERSION) <= 0) return;      // up to date
  if (updateGaveUp(r.v)) return;                  // tried and went back: wait for a newer one
  installApproved(r);
}
void installApproved(const AutoRel& r) {
  NetworkClientSecure c; c.useBuiltinCACertBundle(); HTTPClient h; h.setTimeout(15000);
  if (!h.begin(c, String(AUTO_BASE) + r.file)) return;
  int code = h.GET();
  if (code != 200 || (h.getSize() >= 0 && h.getSize() != r.size) || !Update.begin(r.size)) { h.end(); autoLast = String("download refused (") + code + ")"; return; }
  updating = true; updGot = 0; updTotal = r.size; updPaint();
  mbedtls_sha256_context sc; mbedtls_sha256_init(&sc); bool hashOk = mbedtls_sha256_starts(&sc, 0) == 0;
  NetworkClient* st = h.getStreamPtr(); static uint8_t buf[1024]; bool sawId = false; SignTag tag; ImageRoute route; uint32_t last = millis();
  while (hashOk && st && (long)updGot < r.size && millis() - last < 20000) {
    int n = st->available(); if (n <= 0) { delay(2); continue; }
    n = st->readBytes(buf, min((size_t)sizeof(buf), min((size_t)n, (size_t)(r.size - updGot))));
    if (n <= 0) continue;
    last = millis();
    if (updGot == 0 && buf[0] != 0xE9) break;
    route.feed(buf,n);
    if (!sawId) sawId = tag.feed(buf, n);
    if (mbedtls_sha256_update(&sc, buf, n) != 0) { hashOk = false; break; }
    if (Update.write(buf, n) != (size_t)n) break;
    updGot += n;

  }
  h.end();
  uint8_t d[32] = {}; hashOk = hashOk && mbedtls_sha256_finish(&sc, d) == 0; mbedtls_sha256_free(&sc);
  char hex[65]; for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", d[i]);
  bool good = hashOk && (long)updGot == r.size && r.sha.equalsIgnoreCase(hex) && sawId && route.accepts('S',productLocked);
  if (!good || !Update.end()) { Update.abort(); updating = false; autoLast = "v" + r.v + " not installed"; Serial.println("Auto update: " + autoLast); return; }
  updateTried(r.v);
  Serial.println("Auto update: installed v" + r.v + ", restarting");
  delay(100);
  ESP.restart();
}

bool readingExpired(bool mismatch, uint32_t age) {
  return mismatch || age >= 750U;
}

// Only plain values cross the task boundary. The loop owns all display and flash writes.
struct DisplayReport {
  uint32_t ip,at;
  bool approved;
  char token[17],sn[16],key[17],job[9];
};
struct DisplayRelease {
  uint32_t at;
  char token[17],version[12],file[96],sha[65];
  long size;
};
QueueHandle_t reportQueue=nullptr,releaseQueue=nullptr;
void reportWorker(void*) {
  DisplayReport report;
  uint32_t checked=0, backoff=0;
  for(;;) {
    if(xQueueReceive(reportQueue,&report,portMAX_DELAY)!=pdTRUE)continue;
    if(millis()-report.at>3000 || WiFi.status()!=WL_CONNECTED) continue;
    WiFiClient client; HTTPClient h;
    h.setReuse(false);h.setConnectTimeout(500);h.setTimeout(800);
    if(!h.begin(client,IPAddress(report.ip).toString(),80,"/api/builtin"))continue;
    h.addHeader("Content-Type","application/x-www-form-urlencoded");
    const int code=h.POST(String("link=")+report.token+"&sn="+report.sn+"&v=" SIGN_VERSION "&k="+report.key+"&job="+report.job);   // job: which WiFi details it joined with, so the meter can confirm them without a return wire
    h.end();
    if(code!=200 || !report.approved || millis()-checked<backoff)continue;
    checked=millis();backoff=300000;
    String json;
    if(!autoGet(String(AUTO_BASE)+"auto.json",json))continue;
    AutoRel rel=autoParse(json);
    if(!rel.v.length() || rel.file.length()>=96)continue;
    if(verCmp(rel.v,SIGN_VERSION)<=0){backoff=21600000;continue;}
    DisplayRelease result{};
    result.at=millis();result.size=rel.size;
    strlcpy(result.token,report.token,sizeof(result.token));
    strlcpy(result.version,rel.v.c_str(),sizeof(result.version));
    strlcpy(result.sha,rel.sha.c_str(),sizeof(result.sha));
    strlcpy(result.file,rel.file.c_str(),sizeof(result.file));
    xQueueOverwrite(releaseQueue,&result);
  }
}
void startReports(){
  reportQueue=xQueueCreate(1,sizeof(DisplayReport));
  releaseQueue=xQueueCreate(1,sizeof(DisplayRelease));
  if(reportQueue && releaseQueue && xTaskCreate(reportWorker,"sign-report",9216,nullptr,1,nullptr)==pdPASS)return;
  if(reportQueue)vQueueDelete(reportQueue);
  if(releaseQueue)vQueueDelete(releaseQueue);
  reportQueue=releaseQueue=nullptr;
  Serial.println("Update reporting unavailable. Wired readings remain active.");
}
void reportDisplay(uint32_t ip,const char* token,bool approved) {
  static uint32_t lastReport=0;
  if(!ip || !reportQueue || WiFi.status()!=WL_CONNECTED)return;
  if(!lastReport || millis()-lastReport>=5000){
    lastReport=millis();
    DisplayReport report{};
    report.ip=ip;report.at=lastReport;report.approved=approved;
    strlcpy(report.sn,serialNo.c_str(),sizeof(report.sn));
    strlcpy(report.token,token,sizeof(report.token));
    if(!saveError && WiFi.SSID()==wSsid)strlcpy(report.job,joinedJob,sizeof(report.job));
    strlcpy(report.key,updKey,sizeof(report.key));
    xQueueOverwrite(reportQueue,&report);
  }
  DisplayRelease result;
  if(xQueueReceive(releaseQueue,&result,0)==pdTRUE && approved && millis()-result.at<10000 &&
     !strcmp(token,result.token) && !updating) {
    AutoRel rel;
    rel.v=result.version;rel.file=result.file;rel.sha=result.sha;rel.size=result.size;
    if(rel.v.length() && rel.file.length() && rel.sha.length()==64 && !updateGaveUp(rel.v))installApproved(rel);
  }
}
// UART carries all readings. WiFi only reports this display for updates.
// Only a fresh meter session may provision this display. Never log the payload.
void receiveCableNetwork(char* line,unsigned n,const char* token){
  static char previous[25]={};
  if(n<39||n>229||strncmp(line,token,16)||strncmp(line+16,":W",2)||line[n-9]!='*'||
     (n-37)%2||strspn(line+18,"0123456789abcdef")!=n-27||
     strspn(line+n-8,"0123456789abcdef")!=8||
     esp_rom_crc32_le(0,(uint8_t*)line,n-9)!=strtoul(line+n-8,nullptr,16))return;
  char id[25]={};memcpy(id,token,16);memcpy(id+16,line+18,8);
  if(!strcmp(id,previous))return;
  auto byteAt=[](const char* p){char h[3]={p[0],p[1],0};return (unsigned)strtoul(h,nullptr,16);};
  unsigned ss=byteAt(line+26),len=(n-37)/2;
  if(!ss||ss>32||len<ss||len-ss>64)return;
  CableNetwork net{},check{};
  for(unsigned i=0;i<len;i++){
    char c=byteAt(line+28+2*i);
    if(!c)return;
    if(i<ss)net.ssid[i]=c;else net.pass[i-ss]=c;
  }
  memcpy(joinedJob,id+16,9);
  bool changed=wSsid!=net.ssid || wPass!=net.pass;
  saveError=changed && (prefs.putBytes("cableNet",&net,sizeof(net))!=sizeof(net)||
    prefs.getBytes("cableNet",&check,sizeof(check))!=sizeof(check)||memcmp(&net,&check,sizeof(net)));
  if(saveError)return;
  strcpy(previous,id);
  if(changed || WiFi.status()!=WL_CONNECTED){
    wSsid=net.ssid;wPass=net.pass;
    WiFi.disconnect(false,false);
    WiFi.begin(wSsid.c_str(),wPass.length()?wPass.c_str():nullptr);
  }
}
void sendCableStatus(const char* token){
  static uint32_t sent=0;
  if(sent && millis()-sent<1000)return;
  sent=millis();
  const bool connected=WiFi.status()==WL_CONNECTED && wSsid.length() && WiFi.SSID()==wSsid && (uint32_t)WiFi.localIP()!=0;
  char msg[48];
  int n=snprintf(msg,sizeof(msg),"%s:R%s%c%s",token,joinedJob,saveError?'E':connected?'C':'D',SIGN_VERSION);
  if(n>0 && n<(int)sizeof(msg))Serial1.printf("@%s*%08lx\n",msg,(unsigned long)esp_rom_crc32_le(0,(uint8_t*)msg,n));
}

bool parseProductFrame(const char *line,uint32_t& ip) {
  size_t n=strlen(line);
  if(n<41 || n>=192 || line[n-9]!='*' || line[16]!=':' || line[25]!=':' ||
      line[26]!='{' || line[n-10]!='}') return false;
  for(int i=0;i<16;i++)if(!isxdigit((unsigned char)line[i]))return false;
  for(int i=0;i<8;i++)if(!isxdigit((unsigned char)line[17+i]) || !isxdigit((unsigned char)line[n-8+i]))return false;
  if(esp_rom_crc32_le(0,(const uint8_t*)line,n-9)!=strtoul(line+n-8,nullptr,16))return false;
  ip=strtoul(line+17,nullptr,16);
  return true;
}
void displayLink() {
  static bool active=false, collecting=false, started=false, approved=false;
  static unsigned pos=0;
  static char line[232], token[17]={};
  static uint32_t seen=0,ip=0;
  if(!started){
    static uint32_t lastTry=0;
    if(lastTry && millis()-lastTry<5000)return;
    lastTry=millis();
    Serial1.setRxBufferSize(1024);
    Serial1.begin(115200,SERIAL_8N1,8,18);
    if(!Serial1){show=S_NOSIG;paint();Serial1.end();return;}
    startReports();started=true;
  }
  static uint32_t serviced=0;
  // Do not replay old measurements after a blocked upload or diagnostic test.
  if((active||collecting) && millis()-serviced>=750){
    active=false;collecting=false;
    for(int n=Serial1.available();n>0;--n)Serial1.read();
  }
  serviced=millis();
  for(int n=Serial1.available();n>0;--n){
    int c=Serial1.read();
    if(c=='@'){pos=0;collecting=true;continue;}
    if(!collecting)continue;
    if(c=='\n'){
      collecting=false;line[pos]=0;
      if(pos>=18 && line[16]==':' && line[17]=='W'){
        if(active && millis()-seen<750)receiveCableNetwork(line,pos,token);
        memset(line,0,sizeof(line));continue;
      }
      if(parseProductFrame(line,ip)){
        line[pos-9]=0;
        if(strncmp(token,line,16)){haveLevel=false;held=-1;}
        memcpy(token,line,16);
        String reading(line+26);
        takeReading(reading);approved=jTrue(reading,"au");
        seen=millis();active=true;
      }
    }else if(c<32 || c>126 || pos>=sizeof(line)-1) collecting=false;
    else line[pos++]=c;
  }
  if(!active || millis()-seen>=750){
    active=false;show=S_NOSIG;haveLevel=false;held=-1;
  }
  if(millis()-lastPaint>=50){paint();lastPaint=millis();}
  if(active){sendCableStatus(token);reportDisplay(ip,token,approved);}
}
void loop() {
  uint32_t now = millis();
  matrix.sampleRefresh(now);
  updateTrialTick(now);
#ifdef POCKETSPL_INTEGRATED
  if (!updating) { if(!Service::reserved())buttons();serialIn(); }
  static bool dark=false; if(Service::reserved()){if(!dark)matrix.darkForUpdate();dark=true;delay(1);return;}dark=false;
#else
  if (!updating) { buttons(); serialIn(); }
#endif
  if (testMode && now - testFrom > 600000) {                   // left on, or a stuck button at start: back to work after 10 min
    testMode = testUsb = false; upSince = 0; downWas = digitalRead(BTN_DOWN) == LOW; Serial.println("Test picture off.");
  }
  if (testMode) { if (now - lastPaint > 100) { lastPaint = now; drawTest(now); } delay(2); return; }
  if (setupMode) {
    if (!apReady) {
      static uint32_t retry = 0;
      if (now - retry >= 5000) { retry = now; startPortal(); }
      delay(2); return;
    }
    dns.processNextRequest(); web.handleClient();
    static uint32_t alone = 0;                    // setup opened by accident: nobody joined for 10 min, so back to the saved WiFi
    if (!alone || WiFi.softAPgetStationNum() > 0) alone = now ? now : 1;
    if ((wSsid.length() || productLocked) && now - alone > 600000) ESP.restart();
    if (now - lastPaint > 500) { lastPaint = now; matrix.fillScreen(0); textLines("WIFI SETUP", "JOIN WIFI", AP_NAME, cWhite()); matrix.show(); }
    delay(2); return;
  }
  if(pairOpen){servicePair();delay(2);return;}
  web.handleClient();
  if (updating) { if (millis() - updAt > 30000) { Update.abort(); closePhoneHash(); updating = updOk = false; } delay(1); return; }   // no polling while an update comes in
  {                                              // the WiFi library gives up for good after some refusals: start over every 2 min
    static uint32_t offAt = 0;
    if (WiFi.status() == WL_CONNECTED || !wSsid.length()) offAt = now;
    else if (now - offAt >= 120000) { offAt = now; WiFi.disconnect(false, false); WiFi.begin(wSsid.c_str(), wPass.length() ? wPass.c_str() : nullptr); }
  }
  if (productLocked) { displayLink();delay(2);return; }
  if (WiFi.status() != WL_CONNECTED) {
    if (show != S_WIFI) { show = S_WIFI; held = -1; }
    if (haveMeter) tcp.stop();
    haveMeter = false; mdnsUp = false; lastFindAt = 0;
  } else {
    if (!mdnsUp) { MDNS.end(); mdnsUp = MDNS.begin(signHost.c_str()); }
    if (unlinked) { show=S_PAIR; haveLevel=false; held=-1; }
    else if (!haveMeter) {
      if (show == S_WIFI) show = S_FIND;
      if (now - lastFindAt > 3000 || !lastFindAt) {
        paint();
        haveMeter = findMeter(); lastFindAt = millis(); fails = 0;
        if (haveMeter) { lastGoodAt = millis(); Serial.printf("Meter at %s\n", meterIp.toString().c_str()); }
        else if (chooseMeter) show = S_PAIR;
        else if (show != S_FIND) show = S_NOSIG;
      }
    } else if (now - lastPoll >= (fails ? 300U : 100U)) {
      lastPoll = now;
      String b;
      if (getLive(meterIp, b, 650)) { fails = 0; lastGoodAt = millis(); takeReading(b); paint(); lastPaint = millis(); if (jTrue(b, "au")) autoUpdate(); }
      else {
        ++fails;
        if (readingExpired(wrongMeter, millis() - lastGoodAt)) { show = S_NOSIG; held = -1; haveLevel = false; }
        if (wrongMeter || fails >= 4) { haveMeter = false; lastFindAt = 0; tcp.stop(); }
      }     // meter may have a new address: look again
    }
  }
  if (millis() - lastPaint >= 50) { lastPaint = millis(); paint(); }
  delay(2);
}

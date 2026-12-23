#pragma once
// An update that doesn't start undoes itself. The same file is used by the meter and the signs (both have `prefs` and `verCmp`).
// After an update the chip runs the new software "on trial". Once it has run normally for 10 seconds it's kept. If it
// crashes or restarts before that, the chip starts the previous version again by itself. Software loaded by USB isn't
// on trial. "updTry" remembers which version was put in, so a version that didn't start isn't installed again by itself.
#include "esp_ota_ops.h"
extern "C" bool verifyRollbackLater() { return true; }   // Arduino would keep the new version before our code has even run
const uint32_t TRIAL_MS = 10000;
String badUpdate = "";                        // a version that was tried and went back ("updBadN" times)
void updateTried(const String& v) { prefs.putString("updTry", v); }
bool updateTrialStart(const char* running) {  // at start; true = the last update went back to this version
  String t = prefs.getString("updTry", ""); badUpdate = prefs.getString("updBad", "");
  if (!t.length() || t == running) return false;
  prefs.putUChar("updBadN", t == badUpdate ? min(prefs.getUChar("updBadN", 0) + 1, 9) : 1);
  badUpdate = t; prefs.putString("updBad", t); prefs.remove("updTry");
  return true;
}
bool updateGaveUp(const String& v) { return v == badUpdate && prefs.getUChar("updBadN", 0) >= 2; }   // went back twice (once could be a power cut)
void updateTrialTick(uint32_t now) {          // from loop: the 10 seconds count from the first time round, not from power-on
  static bool done = false, begun = false; static uint32_t from = 0;
  if (done) return;
  if (!begun) { begun = true; from = now; }
  if (now - from < TRIAL_MS) return;
  done = true;
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
    esp_ota_mark_app_valid_cancel_rollback();
    Serial.println("Update kept: running normally");
  }
  if (prefs.isKey("updTry")) prefs.remove("updTry");
}

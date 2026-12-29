// Wi-Fi: commands, pictures and new programs without a cable. Network name, password and a key are put
// in once over USB ("wifi set") and kept in the board. The radio is off until it is needed, because on
// the battery it makes lines in the camera picture. It comes on when the trigger is held for 3 s (again
// = off) or held at switch-on, by "wifi on", and after a planned restart. The camera then looks for the
// network for 30 s and waits for the PC until 10 minutes after its last word. loop calls wireless and
// keepProgram, setup calls wifiOn and startTrial, commands.h calls wifiOn, wifiOff, wifiCommand and
// takeUpdate. Everything here runs in the loop task.
#pragma once

// --- Connection ---
// The camera waits for one PC on TCP port NET_PORT and greets it with "THERMALCAM 1 " and 32 random hex
// digits. The PC must answer with the HMAC-SHA256 of these digits, made with the key, as 64 hex digits,
// and gets "ok". Then it sends commands as over USB. Every new program is checked with the key as well.
const int NET_PORT = 4747;
NetworkServer netServer(NET_PORT);
NetworkClient pc;
uint8_t netKey[32];
// The latest of these: the start of the search for the network, the moment the board got its address,
// the last word of a PC that knows the key.
uint32_t netSince = 0;
// How long the radio waits for that PC before it goes off, in ms.
uint32_t netWait = 600000;
// A PC with the key has connected since this start. A new program on trial needs that (keepProgram).
bool pcSpoke = false;

// The HMAC-SHA256 of n bytes, made with the key: 64 hex digits and a closing zero.
void hmac(const void* data, size_t n, char* hex) {
  uint8_t sum[32];
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), netKey, sizeof netKey, (const uint8_t*)data,
                  n, sum);
  for (int i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", sum[i]);
}
// Are two texts the same? It takes equally long wherever they differ, so the time gives nothing away.
bool sameText(const char* a, const char* b) {
  int d = strlen(a) != strlen(b);
  for (; *a && *b; a++, b++) d |= *a ^ *b;
  return !d;
}
// Hex digits to bytes. Returns the number of bytes, or -1 if they are not clean or more than "most".
int fromHex(const char* hex, uint8_t* to, int most) {
  int n = 0;
  for (; hex && hex[0] && hex[1]; hex += 2) {
    int v;
    if (n >= most || sscanf(hex, "%2x", &v) != 1) return -1;
    to[n++] = v;
  }
  return hex && !*hex ? n : -1;
}

// The radio disturbs the camera chip on the battery. The lines across the picture are 1.3 brightness steps
// strong while the radio only waits, and 2.4 in every 4th or 5th picture; without the radio they are 0.8.
void wifiOff() {
  pc.stop();
  netServer.end();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  net = NET_OFF;
  radioWants = false;
  notice("WIFI OFF");
}
// Switches the radio on, if it has been set up.
void wifiOn() {
  if (net != NET_OFF || !prefs.begin("net", true)) return;
  char name[33] = {}, pass[65] = {};
  const bool on = prefs.getBool("on", false) && prefs.getBytes("name", name, 32) > 0 &&
                  prefs.getBytes("key", netKey, 32) == 32;
  prefs.getBytes("pass", pass, 64);
  prefs.end();
  if (!on) return;
  // The camera task gives back the fast memory that the radio needs (handMemory).
  radioWants = true;
  for (int i = 0; i < 100 && handFast; i++) delay(5);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("thermalcam");
  WiFi.begin(name, pass);
  // Enough for a flat. At full strength the pulses of current reach 300 mA.
  WiFi.setTxPower(WIFI_POWER_11dBm);
  net = NET_SEEK;
  netSince = millis();
  notice("WIFI ON");
}
// The command "wifi": set (over USB only), on, off, or nothing for the state alone. The answer
// never contains name, password or key.
void wifiCommand(const char* what) {
  if (what && !strcmp(what, "set") && talk == &Serial) {
    uint8_t name[33], pass[65], key[33];
    const int n = fromHex(strtok(nullptr, " "), name, 32), p = fromHex(strtok(nullptr, " "), pass, 64),
              k = fromHex(strtok(nullptr, " "), key, 32);
    const bool ok = n > 0 && p >= 0 && k == 32 && prefs.begin("net", false);
    if (ok) {
      prefs.clear();
      prefs.putBytes("name", name, n);
      prefs.putBytes("pass", pass, p);
      prefs.putBytes("key", key, k);
      prefs.putBool("on", true);
      prefs.end();
    }
    memset(pass, 0, sizeof pass);
    if (!ok) {
      talk->println("error: wifi set <name> <password> <key>, all as hex");
      return;
    }
    if (net != NET_OFF) wifiOff();
    wifiOn();
  } else if (what && !strcmp(what, "set")) {
    talk->println("error: wifi set works only over USB");
    return;
  } else if (what && !strcmp(what, "on")) {
    netWait = 600000;
    wifiOn();
    if (net != NET_OFF) notice("WIFI ON");  // The notice also comes when the radio is on already.
  } else if (what && !strcmp(what, "off")) {
    talk->println("ok wifi=off");
    pc.flush();
    delay(50);
    wifiOff();
    return;
  }
  talk->printf("ok wifi=%s ip=%s signal=%d ram=%u block=%u\n",
               net == NET_OFF    ? "off"
               : net == NET_SEEK ? "seeking"
               : pcKnown         ? "pc"
                                 : "waiting",
               net == NET_READY ? WiFi.localIP().toString().c_str() : "-", net == NET_READY ? WiFi.RSSI() : 0,
               (unsigned)ESP.getFreeHeap(), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
}

// --- New program over the network ---
// "update <bytes> <hmac of the bytes>", the answer "ok send", then the bytes. The new program is
// written beside the present one and started only if the HMAC is right. After "ok send" the board
// restarts in any case, because the tasks of the sensors have been stopped. A new program is on
// trial at first (keepProgram).

// What a program on trial has to show: 1 = camera, 2 = heat sensor, 4 = a connection to a PC with the key.
uint8_t trialNeeds = 0;
// A planned restart is not counted as a fault (countStop).
void restartNow() {
  if (prefs.begin("health", false)) {
    prefs.putBool("planned", true);
    prefs.end();
  }
  esp_restart();
}
void takeUpdate(int size, const char* sum) {
  if (battery.low || battery.lost()) {
    talk->println("error: check battery or use USB with power button off");
    return;
  }
  // It would overwrite the way back.
  if (onTrial) {
    talk->println("error: this program is still on trial, try again in 3 minutes");
    return;
  }
  if (talk == &Serial || size < 100000 || strlen(sum) != 64 || !Update.begin(size)) {
    talk->println("error: no update");
    return;
  }
  // The new program needs every sensor that works now, and the PC: without it the next program could
  // not come this way. This must be found out before the tasks of the sensors are stopped.
  const uint8_t needs = (camOK && camLive()) | (thOK && heatLive()) << 1 | 4;
  for (const char* task : {"camera", "thermal"})
    if (TaskHandle_t h = xTaskGetHandle(task)) vTaskSuspend(h);
  tft.fillScreen(C_BLACK);
  tft.setTextDatum(lgfx::textdatum_t::middle_center);
  tft.setTextPadding(300);
  tft.setTextColor(C_WHITE, C_BLACK);
  tft.drawString("NEW PROGRAM", 240, 130, &fonts::Font4);
  mbedtls_md_context_t md;
  mbedtls_md_init(&md);
  mbedtls_md_setup(&md, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1);
  mbedtls_md_hmac_starts(&md, netKey, sizeof netKey);
  talk->println("ok send");
  static uint8_t* const buf = (uint8_t*)large(2048);
  int got = 0, shown = -1;
  uint32_t last = millis();
  const uint32_t from = last;
  while (got < size && ageOf(last) < 10000 && ageOf(from) < 120000 && pc.connected()) {
    const int n = pc.read(buf, min(2048, size - got));
    if (n <= 0) {
      delay(2);
      continue;
    }
    last = thBeat = millis();
    mbedtls_md_hmac_update(&md, buf, n);
    if (Update.write(buf, n) != (size_t)n) break;
    got += n;
    if (got * 20 / size != shown) {
      shown = got * 20 / size;
      char s[16];
      snprintf(s, sizeof s, "%d %%", shown * 5);
      tft.drawString(s, 240, 180, &fonts::Font4);
    }
  }
  uint8_t raw[32];
  char hex[65];
  mbedtls_md_hmac_finish(&md, raw);
  mbedtls_md_free(&md);
  for (int i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", raw[i]);
  bool ok = got == size && sameText(hex, sum);
  // Before Update.end: from then on the new program starts, even if the power is cut at this moment.
  if (ok && prefs.begin("health", false)) {
    prefs.putUChar("needs", needs);
    prefs.end();
  }
  ok = ok && Update.end(true);
  if (!ok) Update.abort();
  talk->println(ok ? "ok starting the new program" : "error: broken or wrong key, the old program stays");
  pc.flush();
  tft.drawString(ok ? "STARTING" : "NOT TAKEN", 240, 180, &fonts::Font4);
  delay(500);
  restartNow();
}
// The Arduino core would accept a new program at its first start. It has to prove itself first.
extern "C" bool verifyRollbackLater() { return true; }
// Finds out after a start whether this program is on trial.
void startTrial() {
  esp_ota_img_states_t state;
  onTrial = esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
            state == ESP_OTA_IMG_PENDING_VERIFY;
  if (onTrial && prefs.begin("health", true)) {
    trialNeeds = prefs.getUChar("needs", 0);
    prefs.end();
  }
  // After an update over the network the PC must be able to connect again.
  if (onTrial && callPc) trialNeeds |= 4;
}
// Once a second while a program is on trial. Within three minutes new pictures must have come from
// every needed sensor for 60 seconds, and a PC with the key must have connected. If not, the board goes
// back to the older program. Seconds in HOLD do not count as working, but the three minutes go on.
void keepProgram() {
  static uint32_t at = 0, camWas = 0, heatWas = 0;
  // Seconds in which new pictures have come from every sensor that is needed.
  static int fine = 0;
  if (!onTrial || ageOf(at) < 1000) return;
  at = millis();
  if (!frozen && (!(trialNeeds & 1) || camFrames != camWas) && (!(trialNeeds & 2) || thFrames != heatWas))
    fine++;
  camWas = camFrames;
  heatWas = thFrames;
  if (fine >= 60 && (!(trialNeeds & 4) || pcSpoke) && esp_ota_mark_app_valid_cancel_rollback() == ESP_OK)
    onTrial = false;
  else if (millis() > 180000) {
    if (prefs.begin("health", false)) {
      prefs.putBool("planned", true);
      prefs.end();
    }
    esp_ota_mark_app_invalid_rollback_and_reboot();  // This only returns if there is no older program.
    onTrial = false;
  }
}

void runCommand(char* line);
// To be called all the time. Finds the network, lets one PC in, checks its key and runs its commands.
void wireless() {
  static char line[200], greeting[33];
  static int n = 0;
  static uint32_t helloAt = 0;  // when the present caller got its greeting
  if (net == NET_OFF) return;
  if (net == NET_SEEK) {
    if (WiFi.status() == WL_CONNECTED) {
      netServer.begin();
      netServer.setNoDelay(true);
      net = NET_READY;
      netSince = millis();
    }
    // A program on trial searches again, because it needs the PC.
    else if (ageOf(netSince) > 30000) {
      wifiOff();
      notice("WIFI NOT FOUND");
      if (onTrial) wifiOn();
    }
    return;
  }
  // Nobody with the key has said anything for too long, so the radio goes off. A caller without the key
  // does not keep it on.
  if (!(pcKnown && pc.connected()) && !onTrial && ageOf(netSince) > netWait) {
    wifiOff();
    return;
  }
  // Somebody new is calling and this one is silent: its line is dead.
  if (pc.connected() && ageOf(pcKnown ? netSince : helloAt) > 4000 && netServer.hasClient()) pc.stop();
  if (!pc.connected()) {
    pcKnown = false;
    n = 0;
    pc = netServer.accept();
    if (pc) {
      for (int i = 0; i < 4; i++) sprintf(greeting + i * 8, "%08lx", (unsigned long)esp_random());
      pc.printf("THERMALCAM 1 %s\n", greeting);
      helloAt = millis();
    }
    return;
  }
  // The PC is gone after 10 minutes without a word. A caller has 5 seconds to show that it knows the key.
  if (pcKnown ? ageOf(netSince) > 600000 : ageOf(helloAt) > 5000) {
    pc.stop();
    return;
  }
  // Not more than 1000 at once, or a caller without the key who never stops sending would hold up
  // everything else.
  for (int k = 0; k < 1000 && pc.connected() && pc.available(); k++) {
    const char c = pc.read();
    if (c != '\n' && c != '\r') {
      if (n < (int)sizeof line - 1) line[n++] = c;
      continue;
    }
    line[n] = 0;
    if (!n) continue;
    n = 0;
    if (pcKnown) {
      netSince = millis();
      talk = &pc;
      runCommand(line);
      talk = &Serial;
      continue;
    }
    char want[65];
    hmac(greeting, 32, want);
    pcKnown = sameText(line, want);
    // Any number of tries is allowed, because a key of 32 bytes cannot be guessed.
    if (!pcKnown) {
      pc.stop();
      return;
    }
    pcSpoke = true;
    netSince = millis();
    netWait = 600000;  // From now on 10 minutes after its last word.
    pc.println("ok");
  }
}

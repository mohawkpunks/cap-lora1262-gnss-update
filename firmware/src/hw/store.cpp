#include "store.h"

#include <Arduino.h>
#include <SD.h>
#include <SPI.h>

#include "../core/timeutil.h"

namespace {
constexpr int kLoraNss = 5, kSdCs = 12;
const char *const kDir = "/qzss";
const char *const kLog = "/qzss/log.txt";
bool g_sd;
} // namespace

void store_quiet_lora() {
    /* LoRa（SX1262）は SD と同じ SPI（SCK G40・MISO G39・MOSI G14）にいる。NSS（G5）を上げて、選ばない状態にする。
     * このアプリは LoRa を使わない（アンテナなしの送信は壊れるおそれがある） */
    pinMode(kLoraNss, OUTPUT);
    digitalWrite(kLoraNss, HIGH);
}

bool store_begin() {
    store_quiet_lora();
    pinMode(kSdCs, OUTPUT);
    digitalWrite(kSdCs, HIGH);
    SPI.begin(40, 39, 14, kSdCs);
    /* 電源を入れた直後は SD の準備が遅いことがあるので、少し待ちながら 4 回まで試す（bluesky-cardputerADV と同じ） */
    for (int i = 1; i <= 4; i++) {
        g_sd = SD.begin(kSdCs, SPI, i == 1 ? 20000000 : 4000000, "/sd", 4);
        if (g_sd) break;
        SD.end();
        delay(150);
    }
    printf("store: SD %s\n", g_sd ? "ok" : "none");
    return g_sd;
}

void store_load(AlertList *list) {
    if (!g_sd) return;
    File f = SD.open(kLog, FILE_READ);
    if (!f) return;
    /* 1 行は約 100 文字。一覧に入る数の分だけ、終わりのほうを読む（南海トラフの何通にも分かれる分も見込む） */
    const size_t tail = 16384;
    if (f.size() > tail) {
        f.seek(f.size() - tail);
        f.readStringUntil('\n');
    }
    int n = 0;
    while (f.available()) {
        String s = f.readStringUntil('\n');
        s.trim();
        int y, mo, d, h, mi, se, sat;
        int sp = s.indexOf(' ');
        if (sp < 0) continue;
        int64_t t = 0;
        if (sscanf(s.c_str(), "%d-%d-%dT%d:%d:%dZ", &y, &mo, &d, &h, &mi, &se) == 6 && mo >= 1 && mo <= 12)
            t = to_epoch(y, mo, d, h, mi, se);
        Message m;
        if (message_from_nmea(s.c_str() + sp + 1, &m, &sat) != Sentence::Ok || !m.crc_ok()) continue;
        list->add(m, t, 0, true);
        n++;
    }
    f.close();
    printf("store: %d lines, %d alerts\n", n, list->size());
}

bool store_append(const Message &m, int sat, int64_t now) {
    if (!g_sd) return false;
    SD.mkdir(kDir);
    File f = SD.open(kLog, FILE_APPEND);
    if (!f) {
        g_sd = false; /* SD が抜かれた */
        return false;
    }
    char body[96], when[32] = "-";
    if (now) {
        Civil c = to_civil(now);
        snprintf(when, sizeof when, "%04d-%02d-%02dT%02d:%02d:%02dZ", c.year, c.month, c.day, c.hour, c.minute, c.second);
    }
    snprintf(body, sizeof body, "QZQSM,%02d,%s", sat, m.hex().c_str());
    uint8_t x = 0;
    for (const char *p = body; *p; p++) x ^= (uint8_t)*p;
    size_t w = f.printf("%s $%s*%02X\n", when, body, x);
    f.close();
    if (w == 0) g_sd = false;
    return w > 0;
}

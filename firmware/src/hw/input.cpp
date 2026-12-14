/* キー入力（input.h）。M5Cardputer のライブラリから「いま押されているキーの位置」を読み、前と比べて押したキーを作る
 * （pico-GAME for Cardputer ADV の hal/keyboard.cpp と同じやり方。ライブラリは 1 回に 1 つの出来事しか読まないので、
 * たまっている分を何度か読む） */
#include <M5Cardputer.h>
#include <esp_heap_caps.h>
#include <string.h>

/* M5Cardputer は KEY_ENTER などをマクロで決めている。値を別名で受ける */
namespace m5key {
constexpr uint8_t kBackspace = KEY_BACKSPACE, kTab = KEY_TAB, kEnter = KEY_ENTER, kShift = KEY_LEFT_SHIFT,
                  kCtrl = KEY_LEFT_CTRL, kAlt = KEY_LEFT_ALT, kFn = KEY_FN, kOpt = KEY_OPT;
}
#undef KEY_BACKSPACE
#undef KEY_TAB
#undef KEY_ENTER

#include "input.h"

namespace {

constexpr int kRows = 4, kCols = 14, kQueue = 64;
constexpr uint32_t kRepeatDelay = 400, kRepeatRate = 70;

bool g_down[kRows][kCols];
bool g_text_mode, g_ctrl;
KeyEvent g_q[kQueue];
int g_head, g_tail;
int g_rep_key;
void (*g_hook)(const char *line);
uint32_t g_rep_next;

void push(int code, bool repeat = false) {
    int next = (g_tail + 1) % kQueue;
    if (next == g_head) return;
    g_q[g_tail] = {code, repeat};
    g_tail = next;
}

bool is_mod(uint8_t v) {
    return v == m5key::kShift || v == m5key::kCtrl || v == m5key::kAlt || v == m5key::kFn || v == m5key::kOpt;
}

/* 位置 → キー（修飾キーは 0） */
int key_at(int row, int col, bool fn, bool shift) {
    const KeyValue_t &kv = _key_value_map[row][col];
    uint8_t v = (uint8_t)kv.value_first;
    if (is_mod(v)) return K_NONE;
    if (v == m5key::kBackspace) return K_BACKSPACE;
    if (v == m5key::kTab) return K_TAB;
    if (v == m5key::kEnter) return K_ENTER;
    char c = kv.value_first;
    if (c == '`' && !shift) return K_ESC;
    if (fn || !g_text_mode) {
        switch (c) {
            case ';': return K_UP;
            case '.': return K_DOWN;
            case ',': return K_LEFT;
            case '/': return K_RIGHT;
            default: break;
        }
    }
    if (fn && c >= '1' && c <= '9') return K_F1 + (c - '1');
    return (unsigned char)(shift ? kv.value_second : kv.value_first);
}

bool repeats(int k) { return k == K_UP || k == K_DOWN || k == K_LEFT || k == K_RIGHT || k == K_BACKSPACE; }

int key_by_name(const char *n) {
    static const struct {
        const char *name;
        int code;
    } NAMES[] = {{"up", K_UP},     {"down", K_DOWN}, {"left", K_LEFT}, {"right", K_RIGHT}, {"enter", K_ENTER},
                 {"esc", K_ESC},   {"del", K_BACKSPACE}, {"tab", K_TAB}, {"space", ' '}};
    for (const auto &e : NAMES)
        if (strcmp(n, e.name) == 0) return e.code;
    if (n[0] == 'f' && n[1] >= '1' && n[1] <= '9' && !n[2]) return K_F1 + (n[1] - '1');
    return n[0] && !n[1] ? (unsigned char)n[0] : K_NONE;
}

/* 確かめるための USB シリアルの命令 */
void serial_poll() {
    static char line[256];
    static int len;
    while (Serial.available() > 0) {
        int c = Serial.read();
        if (c != '\n' && c != '\r') {
            if (len < (int)sizeof line - 1) line[len++] = (char)c;
            continue;
        }
        line[len] = 0;
        len = 0;
        if (strcmp(line, "mem") == 0) {
            printf("mem: free %u, largest %u\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                   (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
        } else if (strncmp(line, "type ", 5) == 0) {
            for (const char *p = line + 5; *p; p++) push((unsigned char)*p);
        } else if (strncmp(line, "t ", 2) == 0) {
            int k = key_by_name(line + 2);
            if (k) push(k);
        } else if (strcmp(line, "reboot") == 0) {
            esp_restart();
        } else if (g_hook && line[0]) {
            g_hook(line);
        }
    }
}

void hw_poll() {
    for (int i = 0; i < 16; i++) M5Cardputer.Keyboard.updateKeyList();
    bool now[kRows][kCols] = {};
    bool fn = false, shift = false, ctrl = false;
    for (const auto &p : M5Cardputer.Keyboard.keyList()) {
        if (p.y < 0 || p.y >= kRows || p.x < 0 || p.x >= kCols) continue;
        now[p.y][p.x] = true;
        uint8_t v = (uint8_t)_key_value_map[p.y][p.x].value_first;
        if (v == m5key::kFn) fn = true;
        if (v == m5key::kShift) shift = true;
        if (v == m5key::kCtrl) ctrl = true;
    }
    g_ctrl = ctrl;
    for (int r = 0; r < kRows; r++)
        for (int c = 0; c < kCols; c++) {
            if (now[r][c] && !g_down[r][c]) {
                int k = key_at(r, c, fn, shift);
                if (k) {
                    push(k);
                    if (repeats(k)) {
                        g_rep_key = k;
                        g_rep_next = millis() + kRepeatDelay;
                    }
                }
            }
            if (!now[r][c] && g_down[r][c]) g_rep_key = 0; /* どれかを離したら繰り返しをやめる */
            g_down[r][c] = now[r][c];
        }
    if (g_rep_key && (int32_t)(millis() - g_rep_next) >= 0) {
        push(g_rep_key, true);
        g_rep_next = millis() + kRepeatRate;
    }
}

} // namespace

void input_begin() { Serial.setRxBufferSize(1024); }

bool input_poll(KeyEvent *ev) {
    if (g_head == g_tail) {
        hw_poll();
        serial_poll();
    }
    if (g_head == g_tail) return false;
    *ev = g_q[g_head];
    g_head = (g_head + 1) % kQueue;
    return true;
}

void input_set_text_mode(bool on) { g_text_mode = on; }
bool input_text_mode() { return g_text_mode; }
bool input_ctrl() { return g_ctrl; }
void input_set_serial_hook(void (*fn)(const char *line)) { g_hook = fn; }

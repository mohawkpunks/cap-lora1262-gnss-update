/* PC で確かめるための道具（test/compare.py から使う）。
 * 標準入力の 1 行ごとに：
 *   "<UTC の秒> $QZQSM,..."  解読して出す
 *   "reset"                  一覧を空にする
 * 受信機と同じ道（Receiver → AlertList → decode）を通す */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#include "../firmware/src/core/alerts.h"
#include "../firmware/src/core/receiver.h"
#include "../firmware/src/core/timeutil.h"

static bool got;
static Message msg;

static void print_dcx(const Message &m, int64_t now) {
    static const char *const names[] = {"L", "J", "LOCAL", "OUTSIDE", "UNKNOWN", "NULL"};
    Kind k = dcx_kind(m);
    printf("DCX %s\n", names[(int)k - (int)Kind::LAlert]);
    if (k == Kind::DcxNull) return;
    int64_t t;
    if (dcx_onset(m, now, &t)) printf("onset %lld\n", (long long)t);
    else printf("onset none\n");
    printf("instruction %s\n", dcx_instruction(m).c_str());
    std::string a;
    for (auto &s : dcx_areas(m)) a += "[" + s + "]";
    printf("areas %s\n", a.c_str());
    if (dcx_has_ellipse(m)) {
        Ellipse e = dcx_ellipse(m);
        printf("ellipse %.5f %.5f %.2f %.2f %.4f\n", e.lat, e.lon, e.major_km, e.minor_km, e.azimuth);
    }
}

static void print_report(const Report &r) {
    for (const auto &l : r.lines) {
        if (l.kind == LineKind::Pair) printf("%s: ", l.label.c_str());
        printf("%s\n", l.value.c_str());
    }
}

int main(int argc, char **argv) {
    bool app = argc > 1 && strcmp(argv[1], "--app") == 0; /* アプリの画面に出す文をそのまま見る */
    static char line[4096];
    Receiver rx;
    rx.on_message = [](const Message &m, int) {
        got = true;
        msg = m;
    };
    AlertList list;
    while (fgets(line, sizeof line, stdin)) {
        if (strncmp(line, "reset", 5) == 0) {
            list.clear();
            continue;
        }
        char *nm = strchr(line, ' ');
        if (!nm) continue;
        int64_t now = strtoll(line, nullptr, 10);
        got = false;
        rx.feed((const uint8_t *)nm + 1, (int)strlen(nm + 1), 1);
        printf("=====\n");
        if (!got) {
            printf("REJECTED\n");
            continue;
        }
        Added ad = list.add(msg, now, 1);
        Report r;
        if (ad == Added::Ignored) {
            r = decode(msg, now);
        } else {
            /* 届いた電文の入っている知らせ（同じものが先にあれば、その場所） */
            int at = 0;
            int p, t;
            for (int i = 0; i < list.size(); i++)
                if (list.at(i).m.same_content(msg) || (nankai_page(msg, &p, &t) && nankai_same(list.at(i).m, msg))) {
                    at = i;
                    break;
                }
            r = decode(msg, now, list.at(at).pages.get());
        }
        if (app) {
            printf("[%s] %s%s<%s><%s> %s\n", r.name.c_str(), r.training ? "《訓練》" : "", r.cancelled ? "《解除》" : "",
                   r.status.c_str(), r.priority.c_str(), r.headline.c_str());
            print_report(r);
        } else if (msg.mt() == 44) {
            print_dcx(msg, now);
        } else if (!r.decoded) {
            printf("UNREADABLE\n");
        } else {
            printf("防災気象情報(%s)(%s)(%s)\n", r.name.c_str(), r.status.c_str(), r.priority.c_str());
            if (r.training) printf("*** これは訓練です ***\n");
            else if (msg.bits(41, 2) == 2) printf("*** 取り消しされました ***\n");
            print_report(r);
        }
    }
    return 0;
}

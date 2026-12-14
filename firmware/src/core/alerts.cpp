#include "alerts.h"

#include <string.h>

Added AlertList::add(const Message &m, int64_t now, uint32_t ms, bool log) {
    int mt = m.mt(), page, total;
    if (mt == 44 && dcx_kind(m) == Kind::DcxNull) return Added::Ignored;
    bool nankai = mt == 43 && m.bits(17, 4) == (uint64_t)Kind::Nankai && nankai_page(m, &page, &total);

    for (auto &a : list_) {
        /* 読めない種類は、種類ごとに最新の 1 つだけ残す（毎秒違う中身が来ても一覧が埋まらないように） */
        bool same = mt != 43 && mt != 44 ? a.m.mt() == mt : nankai ? a.pages && nankai_same(a.m, m) : a.m.same_content(m);
        if (!same) continue;
        Added r = Added::Repeat;
        if (nankai) {
            uint64_t before = a.pages->have;
            nankai_put(a.pages.get(), m);
            if (a.pages->have != before) r = Added::Page;
        }
        a.m = m;
        a.count++;
        if (now) a.last = now;
        a.last_ms = ms;
        if (!log) a.from_log = false;
        return r;
    }

    Alert a;
    a.m = m;
    a.first = a.last = now;
    a.last_ms = ms;
    a.count = 1;
    a.from_log = log;
    a.unread = !log;
    if (nankai) {
        a.pages = std::make_shared<NankaiPages>();
        memset(a.pages.get(), 0, sizeof(NankaiPages));
        nankai_put(a.pages.get(), m);
    }
    if (list_.size() >= kMax) list_.pop_back();
    list_.insert(list_.begin(), a);
    return Added::New;
}

Report AlertList::report(int i, int64_t now) const {
    const Alert &a = list_[i];
    return decode(a.m, a.first ? a.first : now, a.pages.get());
}

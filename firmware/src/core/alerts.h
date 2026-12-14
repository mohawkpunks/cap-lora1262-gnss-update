/* 届いた知らせの一覧。同じ電文は何度も届くので、1 つにまとめる（新しいものが先頭） */
#pragma once
#include <memory>
#include <vector>

#include "report.h"

struct Alert {
    Message m;
    int64_t first = 0, last = 0; /* はじめ・最後に届いた時刻（UTC の秒。分からなければ 0） */
    uint32_t last_ms = 0;
    uint32_t count = 0; /* 届いた回数 */
    bool from_log = false; /* SD の記録から読んだだけで、起動してからは届いていない */
    bool unread = true;
    std::shared_ptr<NankaiPages> pages; /* 南海トラフの情報だけ */
};

enum class Added {
    Ignored, /* 中身のない電文 */
    Repeat,  /* もう知っている知らせ */
    Page,    /* 知っている知らせの続きのページ（記録はする） */
    New,
};

class AlertList {
public:
    static const size_t kMax = 60;

    /* now は UTC の秒（分からなければ 0）。log は SD の記録から読むとき true */
    Added add(const Message &m, int64_t now, uint32_t ms, bool log = false);
    void clear() { list_.clear(); }
    int size() const { return (int)list_.size(); }
    Alert &at(int i) { return list_[i]; }
    const Alert &at(int i) const { return list_[i]; }
    Report report(int i, int64_t now) const;
    /* いまも放送されている（この 5 分の間に届いた） */
    static bool on_air(const Alert &a, uint32_t ms) { return !a.from_log && ms - a.last_ms < 300000; }

private:
    std::vector<Alert> list_;
};

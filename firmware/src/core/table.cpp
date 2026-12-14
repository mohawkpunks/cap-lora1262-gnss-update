#include "table.h"

#include <string.h>

static const char *find(const Entry *e, int n, uint64_t code) {
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (e[mid].code == code) return e[mid].text;
        if (e[mid].code < code) lo = mid + 1;
        else hi = mid - 1;
    }
    return nullptr;
}

std::string fill_code(const char *fmt, uint64_t code) {
    char num[21];
    char *p = num + sizeof num - 1;
    *p = 0;
    do *--p = (char)('0' + code % 10);
    while (code /= 10);
    const char *at = strstr(fmt, "%d");
    if (!at) return fmt;
    return std::string(fmt, at) + p + (at + 2);
}

const char *lookup_exact(const Table &t, uint64_t code) { return find(t.e, t.n, code); }

std::string lookup(const Table &t, uint64_t code) {
    if (const char *s = find(t.e, t.n, code)) return s;
    if (t.prefix_n)
        if (const char *s = find(t.prefix, t.prefix_n, code / t.prefix_div)) return fill_code(s, code);
    return t.undefined ? fill_code(t.undefined, code) : std::string();
}

#pragma once
#include <string>
#include <windows.h>
#include <algorithm>
#include <map>
#include <set>
#include <vector>
#include <filesystem>
#include <charconv>
#include <cmath>
#include <chrono>

namespace usage {
using S = std::wstring;
using namespace std::string_literals;
struct InvalidFeed { bool limitExceeded = false; };
inline void require(bool ok) {
    if (!ok)
        throw InvalidFeed{};
}
struct Value {
    wchar_t type{};
    S text;
    std::map<S, Value> fields;
    std::vector<Value> list;
    const Value &get(const S &k) const {
        auto i = fields.find(k);
        require(i != fields.end());
        return i->second;
    }
    S str(size_t n = 64) const {
        require(type == '"' && !text.empty() && text.size() <= n);
        return text;
    }
    S id() const {
        auto s = str();
        require(s.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789_-") == S::npos && s[0] != '-' &&
                s[0] != '_');
        return s;
    }
    double number() const {
        require(type == '#');
        std::string a;
        for (auto c : text)
            a += char(c);
        double v;
        auto r = std::from_chars(a.data(), a.data() + a.size(), v);
        require(r.ec == std::errc{} && r.ptr == a.data() + a.size() && std::isfinite(v));
        return v;
    }
    const auto &array(size_t max) const {
        require(type == '[');
        if (list.size() > max)
            throw InvalidFeed{true};
        return list;
    }
};
// Preserve names until duplicate detection, including escaped spellings.
struct Parser {
    S input;
    size_t p = 0;
    wchar_t peek() { return input[p]; }
    wchar_t take() {
        require(p < input.size());
        return input[p++];
    }
    void space() {
        while (peek() == ' ' || peek() == '\r' || peek() == '\n' || peek() == '\t')
            ++p;
    }
    bool eat(wchar_t c) {
        if (peek() != c)
            return false;
        ++p;
        return true;
    }
    S string() {
        require(take() == '"');
        S out;
        while (!eat('"')) {
            wchar_t c = take();
            if (c == '\\') {
                c = take();
                if (c == 'u') {
                    c = 0;
                    for (int i = 0; i < 4; ++i) {
                        auto h = take();
                        require(iswxdigit(h));
                        c = c * 16 + (h <= '9' ? h - '0' : (h | 32) - 'a' + 10);
                    }
                } else
                    require(c == '"' || c == '/' || c == '\\');
            }
            require(c >= 32 && (c < 127 || c > 159) && !(c >= 0x202a && c <= 0x202e) &&
                    !(c >= 0x2066 && c <= 0x2069));
            out += c;
        }
        if (!out.empty())
            require(WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, out.data(), int(out.size()), nullptr,
                                        0, nullptr, nullptr) > 0);
        return out;
    }
    bool digit() { return peek() >= '0' && peek() <= '9'; }
    void digits() {
        require(digit());
        while (digit())
            ++p;
    }
    Value read(int depth = 0) {
        require(depth <= 32);
        space();
        Value v;
        v.type = peek();
        if (v.type == '"')
            v.text = string();
        else if (v.type == '{' || v.type == '[') {
            bool obj = take() == '{';
            auto end = obj ? '}' : ']';
            space();
            if (!eat(end)) {
                do {
                    space();
                    if (obj) {
                        S k = string();
                        space();
                        require(take() == ':');
                        require(v.fields.emplace(k, read(depth + 1)).second);
                    } else
                        v.list.push_back(read(depth + 1));
                    space();
                } while (eat(','));
                require(take() == end);
            }
        } else if (peek() == 'n' || peek() == 't' || peek() == 'f') {
            for (auto c : S(peek() == 'n' ? L"null" : peek() == 't' ? L"true" : L"false"))
                require(take() == c);
        } else {
            size_t start = p;
            eat('-');
            if (!eat('0'))
                digits();
            if (eat('.'))
                digits();
            if (eat('e') || eat('E')) {
                if (!eat('+'))
                    eat('-');
                digits();
            }
            v.type = '#';
            v.text = input.substr(start, p - start);
        }
        return v;
    }
    Value parse(const std::string &s) {
        require(!s.empty());
        if (s.size() > 65536)
            throw InvalidFeed{true};
        input.resize(s.size());
        int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), input.data(),
                                    int(input.size()));
        require(n > 0);
        input.resize(n);
        auto v = read();
        space();
        require(p == input.size());
        return v;
    }
};
inline double now() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}
inline double timestamp(const S &s) {
    require(s.size() >= 20 && s.back() == 'Z' && s[4] == '-' && s[7] == '-' && s[10] == 'T' && s[13] == ':' &&
            s[16] == ':');
    auto num = [&](size_t pos, int count) {
        WORD x = 0;
        while (count--) {
            auto c = s[pos++];
            require(c >= '0' && c <= '9');
            x = x * 10 + c - '0';
        }
        return x;
    };
    SYSTEMTIME t{num(0, 4), num(5, 2), 0, num(8, 2), num(11, 2), num(14, 2), num(17, 2)};
    FILETIME f{};
    require(SystemTimeToFileTime(&t, &f));
    double fraction = 0;
    if (s.size() != 20) {
        require(s[19] == '.' && s.size() > 21);
        for (size_t i = s.size() - 2; i >= 20; --i)
            fraction = (fraction + num(i, 1)) / 10;
    }
    return (double(f.dwHighDateTime) * 4294967296. + f.dwLowDateTime) / 1e7 - 11644473600. + fraction;
}
inline S local(double t) {
    ULARGE_INTEGER u{};
    u.QuadPart = ULONGLONG((t + 11644473600.) * 1e7);
    FILETIME f{u.LowPart, u.HighPart};
    SYSTEMTIME utc{}, lt{};
    wchar_t date[128]{}, time[128]{};
    if (!FileTimeToSystemTime(&f, &utc) || !SystemTimeToTzSpecificLocalTimeEx(nullptr, &utc, &lt))
        return L"Unavailable";
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &lt, nullptr, date, 128, nullptr);
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &lt, nullptr, time, 128);
    FILETIME lf{};
    SystemTimeToFileTime(&lt, &lf);
    ULARGE_INTEGER l{};
    l.LowPart = lf.dwLowDateTime;
    l.HighPart = lf.dwHighDateTime;
    auto minutes = (LONGLONG(l.QuadPart) - LONGLONG(u.QuadPart)) / 600000000;
    wchar_t offset[32];
    swprintf_s(offset, L" UTC%c%02d:%02d", minutes < 0 ? '-' : '+', int(abs(minutes) / 60),
               int(abs(minutes) % 60));
    return S(date) + L" " + time + offset;
}
struct Quota {
    S source, id, label;
    double left, start, reset, ratio, updated;
    S percent() const {
        if (left == 0)
            return ratio > 1 ? L"0% (over limit)" : L"0%";
        if (left < .01)
            return L"<1%";
        if (left < 1 && left >= .995)
            return L">99%";
        return std::to_wstring(int(round(left * 100))) + L"%";
    }
    S pace() const {
        if (!std::isfinite(start) || !(start <= updated && updated < reset) || !std::isfinite(reset))
            return L"Pace unavailable";
        double delta = 100 * (ratio - (updated - start) / (reset - start));
        if (!std::isfinite(delta))
            return L"Pace unavailable";
        wchar_t b[384];
        swprintf_s(b, L" (%+.1f points)", delta);
        return S(delta > 2 + 1e-10    ? L"Using faster than plan"
                 : delta < -2 - 1e-10 ? L"Using slower than plan"
                                      : L"On pace") +
               b;
    }
    S countdown(double t) const {
        if (!std::isfinite(reset))
            return L"Reset unavailable";
        auto m = LONGLONG(ceil((reset - t) / 60));
        return L"Resets " + local(reset) +
               (m <= 0 ? L" · Awaiting refresh"s
                       : L" · " +
                             std::to_wstring(m >= 1440 ? m / 1440
                                             : m >= 60 ? m / 60
                                                       : m) +
                             (m >= 1440 ? L" d left"
                              : m >= 60 ? L" h left"
                                        : L" min left"));
    }
};
struct Alert {
    S key, text;
    bool pending;
};
struct Source {
    S label;
    double updated{}, expiry{};
    std::vector<Quota> quotas;
    std::vector<Alert> alerts;
    bool invalid = false, tooLarge = false;
    bool live(double t) const { return !invalid && updated <= t + 60 && t < expiry; }
};
inline Source decode(const S &stem, const std::string &bytes, double t) {
    auto v = Parser{}.parse(bytes);
    require(v.get(L"schemaVersion").number() == 1 && v.get(L"source").id() == stem);
    auto &ttl = v.get(L"ttlSeconds");
    double sec = ttl.number();
    require(sec >= 30 && sec <= 86400 && ttl.text.find_first_not_of(L"0123456789") == S::npos);
    Source s;
    s.label = v.get(L"label").str();
    s.updated = timestamp(v.get(L"updatedAt").str());
    require(s.updated <= t + 60);
    s.expiry = s.updated + sec;
    std::set<S> ids;
    for (auto &q : v.get(L"quotas").array(16)) {
        auto bound = [&](S key, double fallback) {
            return !q.fields.count(key) || q.get(key).type == 'n' ? fallback : timestamp(q.get(key).str());
        };
        double a = bound(L"windowStart", -INFINITY), b = bound(L"resetAt", INFINITY),
               limit = q.get(L"limit").number(), used = q.get(L"used").number();
        auto id = q.get(L"id").id();
        require(ids.insert(id).second && a < b && limit > 0 && used >= 0);
        s.quotas.push_back(
            {stem, id, q.get(L"label").str(), std::max(0., 1 - used / limit), a, b, used / limit, s.updated});
    }
    ids.clear();
    for (auto &e : v.get(L"alerts").array(64)) {
        auto id = e.get(L"id").id(), state = e.get(L"state").str();
        require(ids.insert(id).second && (state == L"needs-you" || state == L"done") &&
                timestamp(e.get(L"occurredAt").str()) <= s.updated);
        s.alerts.push_back({stem + L"/" + id, e.get(L"agent").str() + L" · " + e.get(L"summary").str(160),
                            state == L"needs-you"});
    }
    return s;
}
struct Feed {
    std::map<S, Source> sources;
    std::set<S> seen;
    bool overflow = false, error = false;
    std::vector<Quota> sorted(double t) const {
        std::vector<Quota> out;
        for (auto &[key, s] : sources)
            if (s.live(t))
                for (auto &q : s.quotas)
                    if (t < q.reset)
                        out.push_back(q);
        std::sort(out.begin(), out.end(), [](auto &a, auto &b) {
            return std::tie(a.left, a.reset, a.source, a.id) < std::tie(b.left, b.reset, b.source, b.id);
        });
        return out;
    }
    int unread(double t, bool pending) const {
        int count = 0;
        for (auto &[key, s] : sources)
            if (s.live(t))
                for (auto &e : s.alerts)
                    if (e.pending == pending && !seen.count(e.key))
                        ++count;
        return count;
    }
    S title(double t, bool compact = false) const {
        int n = unread(t, true);
        if (n)
            return (compact ? L""s : L"✋ "s) + std::to_wstring(n) + (compact ? L"" : L" Needs you");
        auto q = sorted(t);
        if (!q.empty() && !q.front().left)
            return compact ? L"0%" : L"Limit reached";
        if (unread(t, false))
            return compact ? L"✓" : L"✓ Done";
        return q.empty() ? (compact ? L"AI" : L"AI unavailable") : q.front().percent();
    }
};
} // namespace usage

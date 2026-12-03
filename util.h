// util.h - Shared helpers: simulated clock, ISO-8601 time handling, string/money formatting.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

using DateTime = std::time_t;

// Clock with an adjustable offset so the demo / tests can "fast-forward" time
// (needed to exercise the 10-minute reservation timeout without waiting).
class Clock {
public:
    static DateTime now() { return frozen() ? frozenTime() : std::time(nullptr) + offset(); }
    static void advanceSeconds(long s) {
        if (frozen()) frozenTime() += s;
        else offset() += s;
    }
    static void freeze(DateTime t) { frozen() = true; frozenTime() = t; }  // used by unit tests
    static void unfreeze() { frozen() = false; offset() = 0; }

private:
    static bool& frozen() { static bool f = false; return f; }
    static DateTime& frozenTime() { static DateTime t = 0; return t; }
    static long& offset() { static long o = 0; return o; }
};

namespace util {

inline std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}
inline std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
inline std::string upper(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
inline bool isDigits(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}
// Parses a whole string as a (possibly negative) integer. Returns false on junk such as "12abc".
inline bool parseInt(const std::string& s, int& out) {
    if (s.empty() || s.size() > 9) return false;
    size_t start = (s[0] == '-' || s[0] == '+') ? 1 : 0;
    if (start == s.size() || !isDigits(s.substr(start))) return false;
    out = std::stoi(s);
    return true;
}

inline double round2(double v) { return std::round(v * 100.0) / 100.0; }

inline std::string money(double v) {
    std::ostringstream o;
    o << "$" << std::fixed << std::setprecision(2) << v;
    return o.str();
}
inline std::string fixed(double v, int precision = 1) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(precision) << v;
    return o.str();
}
inline std::string pad(const std::string& s, size_t w) {  // left-aligned, truncating
    return s.size() >= w ? s.substr(0, w) : s + std::string(w - s.size(), ' ');
}
inline std::string padLeft(const std::string& s, size_t w) {  // right-aligned
    return s.size() >= w ? s : std::string(w - s.size(), ' ') + s;
}

// Days since 1970-01-01 for a civil date (portable replacement for timegm).
inline long long daysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<long long>(doe) - 719468;
}

// "2026-11-18T18:10:00Z" -> time_t (UTC). Returns 0 on parse failure.
inline DateTime parseIso(const std::string& s) {
    int Y, M, D, h, mi, sec;
    if (std::sscanf(s.c_str(), "%d-%d-%dT%d:%d:%dZ", &Y, &M, &D, &h, &mi, &sec) != 6) return 0;
    return static_cast<DateTime>(daysFromCivil(Y, static_cast<unsigned>(M), static_cast<unsigned>(D)) * 86400LL +
                                 h * 3600LL + mi * 60LL + sec);
}
inline std::string toIso(DateTime t) {
    std::tm* tmv = std::gmtime(&t);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", tmv);
    return buf;
}
inline std::string fmtDateTime(DateTime t) {  // local time, for display
    std::tm* tmv = std::localtime(&t);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", tmv);
    return buf;
}
inline std::string fmtClock(DateTime t) {  // local HH:MM:SS, for display
    std::tm* tmv = std::localtime(&t);
    char buf[16];
    std::strftime(buf, sizeof(buf), "%H:%M:%S", tmv);
    return buf;
}
inline std::string fmtDate(DateTime t) {
    std::tm* tmv = std::localtime(&t);
    char buf[16];
    std::strftime(buf, sizeof(buf), "%Y%m%d", tmv);
    return buf;
}

}  // namespace util

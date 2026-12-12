#pragma once
#include <string>
#include <vector>
#include <optional>
#include <cstdint>
#include <algorithm>
#include <cwchar>

using std::wstring;
using std::vector;
using Address = uint64_t;
enum class Kind { Unknown, Vive, Lighthouse };
enum class Power { Sleep, Wake };

struct Station {
    Address mac = 0;
    bool random = false;
    wstring name;
    Kind kind = Kind::Unknown;
    int signal = 0;
    wstring alias;
    uint32_t label = 0;
    int channel = 0;
    int advertised = -1;
};

inline std::optional<Power> advertisedPower(int value) {
    if (value == 0) return Power::Sleep;
    if (value == 3 || value == 11) return Power::Wake;
    return {};
}

inline bool hexDigits(const wstring& s, size_t min, size_t max) {
    return s.size() >= min && s.size() <= max && s.find_first_not_of(L"0123456789abcdefABCDEF") == wstring::npos;
}
inline Kind identify(wstring name) {
    for (auto& c : name) if (c >= L'a' && c <= L'z') c -= 32;
    if (name.compare(0, 4, L"LHB-") == 0 && hexDigits(name.substr(4), 4, 8)) return Kind::Lighthouse;
    if ((name.compare(0, 7, L"HTC BS ") == 0 || name.compare(0, 7, L"HTC BS-") == 0)
        && hexDigits(name.substr(7), 4, 8)) return Kind::Vive;
    return Kind::Unknown;
}
inline wstring hexCode(uint64_t n, int length) {
    wchar_t tmp[32]{};
    swprintf_s(tmp, L"%0*llX", length, static_cast<unsigned long long>(n));
    return tmp;
}
inline wstring macText(Address n) {
    auto t = hexCode(n, 12);
    for (int i = 10; i > 0; i -= 2) t.insert(i, L":");
    return t;
}
inline vector<uint8_t> powerPacket(const Station& s, Power p) {
    if (s.kind == Kind::Lighthouse) return { uint8_t(p == Power::Wake ? 1 : 0) };
    if (s.kind != Kind::Vive) return {};
    // V1 has a timeout, not a hard off command. Run indefinitely on wake.
    // With a known ID we can request a short timeout via command 02.
    bool timed = p == Power::Sleep && s.label && s.label != 0xffffffff;
    vector<uint8_t> data(20, 0);
    data[0] = 0x12;
    data[1] = p == Power::Wake ? 0 : (timed ? 2 : 1);
    data[3] = timed ? 5 : 40;
    uint32_t id = timed ? s.label : 0xffffffff;
    for (int i = 0; i < 4; ++i) data[4 + i] = uint8_t(id >> (8 * i));
    return data;
}

// An unknown snapshot must never be treated as a stopped session.
struct Follow {
    bool enabled = true;
    bool running = false;
    bool known = false;
    uint64_t due = 0;
    static constexpr uint64_t delay = 15000;

    std::optional<Power> observe(std::optional<bool> state, uint64_t now) {
        if (!state.has_value()) return {};
        bool was = running;
        known = true;
        running = *state;
        if (!enabled) { due = 0; return {}; }
        if (running) {
            bool pending = due != 0;
            due = 0;
            if (!was && !pending) return Power::Wake;
        } else {
            if (was) due = now + delay;
            if (due && now >= due) { due = 0; return Power::Sleep; }
        }
        return {};
    }
    std::optional<Power> toggle() {
        enabled = !enabled;
        due = 0;
        if (enabled && running) return Power::Wake;
        return {};
    }
};

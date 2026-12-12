#pragma once
#include "logic.h"
#include <functional>
#include <atomic>
namespace radio {
using Found = std::function<bool(const Station&)>;
using Cancel = std::function<bool()>;
wstring scan(int milliseconds, Found seen, Cancel cancel);
wstring accessPower(const Station& s, std::optional<Power> command, Cancel cancel, int* readValue = nullptr);
wstring channel(const Station& s, int target, Cancel cancel, int* readValue = nullptr);
}

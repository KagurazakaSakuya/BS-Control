#define NOMINMAX
#include <windows.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Bluetooth.Advertisement.h>
#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>
#include <winrt/Windows.Devices.Radios.h>
#include <winrt/Windows.Storage.Streams.h>
#include <mutex>
#include <memory>
#include <chrono>
#include "radio.h"
using namespace winrt;
using namespace Windows::Devices::Bluetooth;
using namespace Windows::Devices::Bluetooth::Advertisement;
using namespace Windows::Devices::Bluetooth::GenericAttributeProfile;
using namespace Windows::Devices::Radios;
using namespace Windows::Storage::Streams;
namespace radio {
template<typename T> auto awaitResult(T op, int milliseconds = 10000) {
    if (op.wait_for(std::chrono::milliseconds(milliseconds)) == Windows::Foundation::AsyncStatus::Started) {
        try { op.Cancel(); } catch (...) {}
        throw wstring(L"连接超时，请靠近基站重试");
    }
    return op.GetResults();
}
static wstring exceptionText(const hresult_error& e) {
    if (e.code() == E_ACCESSDENIED) return L"访问被拒绝，请检查蓝牙权限";
    return L"蓝牙错误 0x" + hexCode(uint32_t(e.code().value), 8);
}
struct Listener {
    std::mutex guard;
    Found found;
    std::atomic<bool> done = false;
    std::atomic<bool> failed = false;
    void finish() {
        std::lock_guard lock(guard);
        found = nullptr;
    }
};

wstring scan(int milliseconds, Found seen, Cancel cancel) {
    auto slot = std::make_shared<Listener>();
    slot->found = std::move(seen);
    try {
        auto adapter = awaitResult(BluetoothAdapter::GetDefaultAsync(), 4000);
        if (!adapter || !adapter.IsLowEnergySupported()) return L"未找到支持 BLE 的蓝牙适配器";
        auto hw = awaitResult(adapter.GetRadioAsync(), 4000);
        if (hw && (hw.State() == RadioState::Off || hw.State() == RadioState::Disabled))
            return L"蓝牙未开启，请在 Windows 设置中打开";
        BluetoothLEAdvertisementWatcher watcher;
        watcher.ScanningMode(BluetoothLEScanningMode::Active);
        auto receive = watcher.Received([slot](auto const&, BluetoothLEAdvertisementReceivedEventArgs const& a) noexcept {
            try {
                auto raw = a.Advertisement().LocalName();
                if (raw.empty()) return;
                wstring name(raw.c_str(), raw.size());
                while (!name.empty() && (name.back() == 0 || name.back() == L' ')) name.pop_back();
                auto kind = identify(name);
                if (kind == Kind::Unknown || !a.BluetoothAddress()) return;
                Station s{a.BluetoothAddress(), a.BluetoothAddressType() == BluetoothAddressType::Random,
                          name, kind, a.RawSignalStrengthInDBm()};
                if (kind == Kind::Lighthouse) for (auto const& md : a.Advertisement().ManufacturerData()) {
                    if ((md.CompanyId() != 0x055d && md.CompanyId() != 0x02ed) || md.Data().Length() < 5) continue;
                    auto reader = DataReader::FromBuffer(md.Data());
                    reader.ReadByte(); reader.ReadByte();
                    int channel = reader.ReadByte();
                    if (channel > 0 && channel <= 16) s.channel = channel;
                    reader.ReadByte();
                    s.advertised = reader.ReadByte();
                    break;
                }
                std::lock_guard lock(slot->guard);
                if (slot->found && !slot->done && slot->found(s)) slot->done = true;
            } catch (...) {}
        });
        auto stopped = watcher.Stopped([slot](auto const&, auto const& a) noexcept {
            try { if (a.Error() != BluetoothError::Success) slot->failed = true; }
            catch (...) { slot->failed = true; }
        });
        watcher.Start();
        auto end = GetTickCount64() + milliseconds;
        while (!slot->done && !slot->failed && !cancel() && GetTickCount64() < end) Sleep(80);
        slot->finish();
        watcher.Received(receive);
        watcher.Stopped(stopped);
        watcher.Stop();
        if (slot->failed) return L"扫描中断，请检查蓝牙适配器和权限";
        return {};
    } catch (const hresult_error& e) { slot->finish(); return exceptionText(e); }
      catch (const wstring& e) { slot->finish(); return e; }
      catch (...) { slot->finish(); return L"无法启动蓝牙扫描"; }
}

static void check(GattCommunicationStatus status) {
    switch (status) {
    case GattCommunicationStatus::Success: return;
    case GattCommunicationStatus::AccessDenied: throw wstring(L"无法访问，请检查系统蓝牙权限");
    case GattCommunicationStatus::Unreachable: throw wstring(L"连接不到基站，请检查电源和距离");
    default: throw wstring(L"基站未响应，请关闭其他管理工具后重试");
    }
}
template<class T> struct AutoClose {
    T& item;
    ~AutoClose() { try { if (item) item.Close(); } catch (...) {} }
};
// A missing power command and zero channel select a read-only probe.
static wstring access(const Station& s, std::optional<Power> command, int ch, Cancel cancel, int* readValue) {
    if (!s.mac || s.kind == Kind::Unknown || identify(s.name) != s.kind) return L"无法识别基站";
    try {
        bool v1 = s.kind == Kind::Vive;
        const guid serviceId(v1 ? L"0000cb00-0000-1000-8000-00805f9b34fb" : L"00001523-1212-efde-1523-785feabcd124");
        const guid fieldId(v1 ? L"0000cb01-0000-1000-8000-00805f9b34fb" : ch>=0 ?
                L"00001524-1212-efde-1523-785feabcd124" : L"00001525-1212-efde-1523-785feabcd124");
        auto type = s.random ? BluetoothAddressType::Random : BluetoothAddressType::Public;
        auto device = awaitResult(BluetoothLEDevice::FromBluetoothAddressAsync(s.mac, type), 6000);
        if (!device) return L"未找到基站，请重新扫描";
        AutoClose closeDevice{device};
        if (cancel()) return L"已取消";
        auto result = awaitResult(device.GetGattServicesForUuidAsync(serviceId, BluetoothCacheMode::Uncached));
        check(result.Status());
        if (!result.Services().Size()) return L"没有找到基站服务";
        auto service = result.Services().GetAt(0);
        AutoClose closeService{service};
        if (cancel()) return L"已取消";
        auto fields = awaitResult(service.GetCharacteristicsForUuidAsync(fieldId, BluetoothCacheMode::Uncached));
        check(fields.Status());
        if (!fields.Characteristics().Size()) return ch>=0 ? L"基站不支持蓝牙换频道" : L"未找到电源控制特征";
        auto field = fields.Characteristics().GetAt(0);
        auto props = field.CharacteristicProperties();
        auto has = [&](auto p){ return (props & p) == p; };
        bool response = has(GattCharacteristicProperties::Write);
        if (!response && !has(GattCharacteristicProperties::WriteWithoutResponse)) return L"基站不支持写入";
        if (!command.has_value() && ch<=0) {
            if (readValue && has(GattCharacteristicProperties::Read)) {
                auto v = awaitResult(field.ReadValueAsync(BluetoothCacheMode::Uncached));
                check(v.Status());
                if (v.Value().Length()) *readValue = DataReader::FromBuffer(v.Value()).ReadByte();
            }
            return {};
        }
        auto packet = ch>0 ? vector<uint8_t>{uint8_t(ch)} : powerPacket(s, *command);
        DataWriter writer;
        writer.WriteBytes(packet);
        auto option = response ? GattWriteOption::WriteWithResponse : GattWriteOption::WriteWithoutResponse;
        if (cancel()) return L"已取消";
        check(awaitResult(field.WriteValueAsync(writer.DetachBuffer(), option)));
        return {};
    } catch (const hresult_error& e) { return exceptionText(e); }
      catch (const wstring& e) { return e; }
      catch (...) { return L"蓝牙通信失败"; }
}
wstring accessPower(const Station& s, std::optional<Power> command, Cancel cancel, int* readValue) {
    return access(s,command,-1,cancel,readValue);
}
wstring channel(const Station& s,int target, Cancel cancel,int* readValue) {
    if(s.kind!=Kind::Lighthouse || target<0 || target>16) return L"仅 2.0 基站支持频道 1 至 16";
    return access(s,std::nullopt,target,cancel,readValue);
}
}

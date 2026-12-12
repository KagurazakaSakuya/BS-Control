#pragma once
#include "logic.h"
#include <windows.h>
#include <tlhelp32.h>
#include <shlobj.h>
#include <memory>
#include <map>
#include <set>
#include <utility>

inline std::optional<bool> steamRunning() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return {};
    PROCESSENTRY32W p{};
    p.dwSize = sizeof(p);
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    std::optional<bool> result;
    if (Process32FirstW(snap, &p)) {
        do {
            if (_wcsicmp(p.szExeFile, L"vrserver.exe") == 0) {
                DWORD owner = 0;
                if (!ProcessIdToSessionId(p.th32ProcessID, &owner) || owner == session) {
                    result = true;
                    break;
                }
            }
        } while (Process32NextW(snap, &p));
        if (!result.has_value() && GetLastError() == ERROR_NO_MORE_FILES) result = false;
    }
    CloseHandle(snap);
    return result;
}
namespace config {
inline wstring folder() {
#ifdef BSCONTROL_TEST
    return L"bin\\test-data";
#else
    PWSTR dir = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &dir))) return {};
    wstring path(dir);
    CoTaskMemFree(dir);
    return path + L"\\BSControl";
#endif
}

inline wstring serialize(const vector<Station>& devices, bool enabled) {
    wstring body = enabled ? L"\ufeffBSControl1\t1\r\n" : L"\ufeffBSControl1\t0\r\n";
    for (auto& s : devices) {
        wstring alias = s.alias.substr(0, 18);
        for (auto& c : alias) if (c < 32) c = L' ';
        body += hexCode(s.mac,12) + L"\t" + (s.random ? L"1" : L"0") + L"\t" + s.name + L"\t"
             + hexCode(s.label,8) + L"\t" + alias + L"\r\n";
    }
    return body;
}
inline bool parse(const wstring& data, vector<Station>& devices, bool& enabled) {
    size_t from = 0;
    auto next = [&](wchar_t sep) {
        size_t pos = data.find(sep,from);
        if (pos == wstring::npos) pos = data.size();
        auto item = data.substr(from,pos-from);
        from = (std::min)(pos+1, data.size());
        return item;
    };
    auto first = next(L'\n');
    if (first != L"\ufeffBSControl1\t1\r" && first != L"\ufeffBSControl1\t0\r") return false;
    enabled = first == L"\ufeffBSControl1\t1\r";
    std::set<Address> seen;
    while (from < data.size() && devices.size() < 60) {
        auto mac = next(L'\t'), rnd = next(L'\t'), name = next(L'\t'), id = next(L'\t'), alias = next(L'\n');
        if (!alias.empty() && alias.back()==L'\r') alias.pop_back();
        if (!hexDigits(mac,12,12) || !hexDigits(id,8,8) || identify(name)==Kind::Unknown ||
            (rnd!=L"1" && rnd!=L"0") || alias.size()>18) return false;
        Address addr = wcstoull(mac.c_str(), nullptr, 16);
        if (addr && seen.insert(addr).second)
            devices.push_back(Station{addr,rnd==L"1",name,identify(name),0,alias,wcstoul(id.c_str(),nullptr,16)});
    }
    return true;
}
inline bool save(const vector<Station>& devices, bool enabled, const wstring& path = folder()) {
    if (path.empty()) return false;
    CreateDirectoryW(path.c_str(),nullptr);
    auto name=path+L"\\settings.txt", temp=path+L"\\settings.tmp";
    auto body=serialize(devices,enabled);
    HANDLE file=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file==INVALID_HANDLE_VALUE) return false;
    DWORD bytes=DWORD(body.size()*sizeof(wchar_t)), count=0;
    bool good=WriteFile(file,body.data(),bytes,&count,nullptr) && count==bytes && FlushFileBuffers(file);
    CloseHandle(file);
    return good && MoveFileExW(temp.c_str(),name.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
}
inline bool load(vector<Station>& devices, bool& enabled, const wstring& path = folder()) {
    if (path.empty()) return false;
    HANDLE file=CreateFileW((path+L"\\settings.txt").c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file==INVALID_HANDLE_VALUE) return GetLastError()==ERROR_FILE_NOT_FOUND || GetLastError()==ERROR_PATH_NOT_FOUND;
    DWORD bytes=GetFileSize(file,nullptr), count=0;
    if (bytes>65536 || (bytes&1)) { CloseHandle(file); return false; }
    wstring data(bytes/2,0);
    bool good=ReadFile(file,data.data(),bytes,&count,nullptr) && count==bytes;
    CloseHandle(file);
    vector<Station> parsed;
    bool mode=false;
    if (!good || !parse(data,parsed,mode)) return false;
    devices=std::move(parsed);
    enabled=mode;
    return true;
}
constexpr auto startupKey=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline wstring startupCommand() {
    wchar_t path[4096]{};
    GetModuleFileNameW(nullptr,path,4096);
    return wstring(L"\"")+path+L"\" --tray";
}
inline bool startsAtLogin() {
    wchar_t value[4200]{};
    DWORD bytes=sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER,startupKey,L"BSControl",RRF_RT_REG_SZ,nullptr,value,&bytes)==ERROR_SUCCESS
        && _wcsicmp(value,startupCommand().c_str())==0;
}
inline bool changeStartup(bool enable) {
    auto command=startupCommand();
    if(enable && command.size()>=260) return false;
    HKEY key{};
    if(RegCreateKeyExW(HKEY_CURRENT_USER,startupKey,0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS) return false;
    auto status = enable ? RegSetValueExW(key,L"BSControl",0,REG_SZ,reinterpret_cast<const BYTE*>(command.c_str()),
                                       DWORD((command.size()+1)*sizeof(wchar_t))) :
                           RegDeleteValueW(key,L"BSControl");
    RegCloseKey(key);
    return status==ERROR_SUCCESS;
}
}

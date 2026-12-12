#pragma once
#include "radio.h"
#include <set>
#include <map>
#include <thread>
#include <winrt/base.h>
#include <windows.h>

namespace jobs {
constexpr UINT message=WM_APP+17;
enum class Type { Found, Working, Sent, Failed, Checking, Confirmed, Changed, Unverified, End };
struct Event {
    Type type;
    Station device{};
    wstring text{};
};
struct Task {
    vector<Station> targets;
    std::optional<Power> command;
    bool automatic = false;
    int channel=0;
    bool refresh=false;
};
inline void pause(int ms, const std::atomic<bool>& stop) {
    for(int left=ms; left>0 && !stop; left-=100) Sleep(100);
}
template<class Push> void perform(Task task, const std::atomic<bool>& stop, Push push) {
    auto cancel=[&stop] { return stop.load(); };
    if(task.channel) {
        if (task.targets.size()!=1 || task.channel<1 || task.channel>16 || task.targets[0].kind!=Kind::Lighthouse) {
            push(Event{Type::End,{},L"频道或基站型号无效"});return;
        }
        Station target=task.targets[0];
        bool seen=false, taken=false;
        auto error=radio::scan(5600,[&](const Station& s) {
            if(s.kind!=Kind::Lighthouse) return false;
            if(target.mac==s.mac && !_wcsicmp(s.name.c_str(),target.name.c_str())) {
                seen=true;target=s;
            } else if(s.channel==task.channel) taken=true;
            push(Event{Type::Found,s});
            return false;
        },cancel);
        if(error.empty() && !seen) error=L"未发现目标基站，未修改频道";
        if(error.empty() && taken) error=L"该频道已被其他基站占用，未修改频道";
        if(stop || !error.empty()) {push(Event{Type::End,{},error});return;}
        if(target.channel==task.channel) {
            push(Event{Type::Changed,target});push(Event{Type::End});return;
        }
        push(Event{Type::Working,target});
        error=radio::channel(target,task.channel,cancel);
        if(stop) {push(Event{Type::End});return;}
        // A channel change may reset the BLE link before the acknowledgement.
        // Verify independently. Never repeat a channel write on a timeout.
        pause(1300,stop);
        bool verified=false;
        if(!stop) radio::scan(8000,[&](const Station& s) {
            if(s.mac==target.mac && s.channel==task.channel && !_wcsicmp(s.name.c_str(),target.name.c_str())) {
                verified=true;
                return true;
            }
            return false;
        },cancel);
        if(!verified && !stop) {
            int actual=0;
            if(radio::channel(target,0,cancel,&actual).empty()) verified=actual==task.channel;
        }
        if(verified) {
            target.channel=task.channel;
            push(Event{Type::Changed,target});
            error.clear();
        } else {
            push(Event{Type::Unverified,target});
            if(error.empty()) error=L"未能确认新频道，请重新扫描后核对";
        }
        push(Event{Type::End,{},error});
        return;
    }
    if (!task.command) {
        auto error=radio::scan(task.refresh?4500:8500,[&](const Station& s) {
            push(Event{Type::Found,s});
            return false;
        },cancel);
        push(Event{Type::End,{},error});
        return;
    }
    // Refresh the Windows cache after a reboot. Ignore unrelated devices.
    auto wanted=*task.command;
    std::set<Address> seen, verify;
    std::map<Address,int> state;
    auto error=radio::scan(4200,[&](const Station& s) {
        push(Event{Type::Found,s});
        for(auto& target : task.targets) {
            if(target.mac!=s.mac || _wcsicmp(target.name.c_str(),s.name.c_str())!=0) continue;
            seen.insert(s.mac);
            target.random=s.random;
            state[s.mac]=s.advertised;
        }
        return seen.size()==task.targets.size();
    },cancel);
    for(auto& s : task.targets) {
        if(stop) break;
        if(!error.empty()) { push(Event{Type::Failed,s,error}); continue; }
        if(task.automatic && seen.count(s.mac) && advertisedPower(state[s.mac])==wanted) {
            push(Event{Type::Confirmed,s});
            continue;
        }
        push(Event{Type::Working,s});
        wstring issue;
        for(int i=0; i<2 && !stop; i++) {
            if(i) pause(800,stop);
            if(stop) break;
            issue=radio::accessPower(s,wanted,cancel);
            if(issue.empty()) break;
        }
        if(stop) break;
        if(!issue.empty()) push(Event{Type::Failed,s,issue});
        else {
            push(Event{Type::Sent,s});
            if(s.kind==Kind::Lighthouse) verify.insert(s.mac);
        }
    }
    if(!stop && !verify.empty()) {
        push(Event{Type::Checking});
        pause(1000,stop);
        if (!stop) radio::scan(wanted==Power::Wake ? 15000 : 9500,[&](const Station& s) {
            if(verify.count(s.mac) && advertisedPower(s.advertised)==wanted) {
                push(Event{Type::Confirmed,s});
                verify.erase(s.mac);
            }
            return verify.empty();
        },cancel);
    }
    push(Event{Type::End,{},error});
}
struct Runner {
    std::thread worker;
    std::atomic<bool> stop=false;
    bool active=false, checking=false;
    Task current;
    void start(HWND hwnd, Task job) {
        stop=false;
        active=true;
        checking=false;
        current=std::move(job);
        worker=std::thread([this,hwnd,task=current]() mutable {
            auto push=[hwnd](Event e) {
                auto item=new Event(std::move(e));
                if(!PostMessageW(hwnd,message,0,reinterpret_cast<LPARAM>(item))) delete item;
            };
            try {
                winrt::init_apartment();
                perform(std::move(task),stop,push);
                winrt::uninit_apartment();
            } catch (...) { push(Event{Type::End,{},L"蓝牙任务异常，请重试"}); }
        });
    }
    void finish() {
        if(worker.joinable()) worker.join();
        active=false;
        checking=false;
    }
    ~Runner() { stop=true; finish(); }
};
}

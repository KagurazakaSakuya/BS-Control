// No physical radios, no startup changes and an isolated settings directory.
#define BSCONTROL_TEST
#include "app.cpp"
#include <cstdio>
#include <cassert>
namespace radio {
vector<Station> stations;
int writes=0, channelWrites=0;
bool missed=false;
wstring scan(int,Found seen,Cancel stop) {
    for(auto& s:stations) if(stop() || seen(s)) break;
    return {};
}
wstring accessPower(const Station& s,std::optional<Power> p,Cancel stop,int*) {
    if(stop() || !p) return L"Skipped";
    for(auto& item:stations) if(item.mac==s.mac){
        writes++;item.advertised=*p==Power::Wake?11:0;
        return {};
    }
    return L"Missing";
}
wstring channel(const Station& s,int value,Cancel stop,int* raw) {
    if(stop())return L"Canceled";
    for(auto& item:stations) if(item.mac==s.mac){
        if(raw) *raw=item.channel;
        if(value){channelWrites++; if(!missed)item.channel=value;}
        return {};
    }
    return L"Missing";
}
}
static void pump(App& a) {
    auto limit=GetTickCount64()+8000;
    while(a.job.active && GetTickCount64()<limit) {
        MSG m{};
        while(PeekMessageW(&m,a.window,jobs::message,jobs::message,PM_REMOVE)){
            std::unique_ptr<jobs::Event> e(reinterpret_cast<jobs::Event*>(m.lParam));
            a.event(*e);
        }
        Sleep(8);
    }
    assert(!a.job.active);
}
int main() {
    assert(identify(L"HTC BS AB1234")==Kind::Vive && identify(L"HTC BS-ab1234")==Kind::Vive);
    assert(identify(L"LHB-ABC00AFE")==Kind::Lighthouse && identify(L"LHB-BAD")==Kind::Unknown);
    assert(identify(L"OTHER DEVICE")==Kind::Unknown && identify(L"LHB-ABZZ1234")==Kind::Unknown);
    Station v1{1234,false,L"HTC BS AB1234",Kind::Vive,0,L"前方"};
    auto bytes=powerPacket(v1,Power::Wake);
    assert(bytes.size()==20 && bytes[0]==18 && bytes[1]==0 && bytes[3]==40 && bytes[4]==255 && !bytes.back());
    assert(powerPacket(v1,Power::Sleep)[1]==1);
    v1.label=0x1234abcd;
    bytes=powerPacket(v1,Power::Sleep);
    assert(bytes[1]==2 && bytes[3]==5 && bytes[4]==0xcd && bytes[7]==0x12);
    assert(powerPacket(Station{},Power::Wake).empty());
    for(int n=0;n<3;n++) {
        Station s{Address(10+n),true,L"LHB-"+hexCode(0xA043FE1+n,8),Kind::Lighthouse,-60};
        s.advertised=0;s.channel=n==2?16:12;
        radio::stations.push_back(s);
    }
    auto& v=radio::stations[0];
    assert(powerPacket(v,Power::Wake)==vector<uint8_t>{1});
    assert(powerPacket(v,Power::Sleep)==vector<uint8_t>{0});
    puts("PASS discovery, V1/V2 packet formats");
    vector<Station> parsed;
    bool follow=true;
    assert(config::save({v,v1},false));
    assert(config::load(parsed,follow) && !follow && parsed.size()==2 && parsed[1].alias==v1.alias && parsed[1].label==v1.label);
    assert(!config::parse(L"garbage",parsed,follow));
    assert(config::save({},true));
    assert(steamRunning().has_value());
    puts("PASS settings round trip and process snapshot");
    App a;
    a.window=CreateWindowW(L"STATIC",L"",0,0,0,10,10,HWND_MESSAGE,nullptr,GetModuleHandle(nullptr),nullptr);
    assert(a.window);
    a.observe(false,10);
    assert(!a.job.active && !a.follow.due);
    a.action({Scan});pump(a);
    assert(a.rows.size()==3 && a.count()==0 && a.conflict() && !a.used(14));
    a.action({EnrollAll});
    assert(a.count()==3 && !a.job.active);
    assert(config::load(parsed,follow) && parsed.size()==3 && follow);
    a.action({Channel,10});
    a.action({PickChannel,16});
    assert(a.picker==10 && !a.chosen);
    a.action({PickChannel,14});
    assert(a.chosen==14);
    radio::stations[2].channel=14;
    a.action({ApplyChannel});pump(a);
    assert(!radio::channelWrites && a.conflict() && a.noteColor==amber);
    a.action({Channel,10});a.action({PickChannel,9});a.action({ApplyChannel});pump(a);
    assert(radio::channelWrites==1 && a.find(10)->s.channel==9 && !a.conflict());
    radio::missed=true;
    a.action({Channel,10});a.action({PickChannel,16});a.action({ApplyChannel});pump(a);
    assert(radio::channelWrites==2 && !a.find(10)->s.channel && !a.complete() && a.noteColor==amber);
    a.action({Scan});pump(a);
    assert(a.find(10)->s.channel==9);
    puts("PASS conflict, occupied channel lock, late collision, channel write, missing confirmation");
    a.observe(true,100);pump(a);
    assert(radio::writes==3 && a.confirmed==3);
    a.observe(true,500);a.observe(false,600);a.observe(true,13000);
    assert(!a.follow.due && !a.job.active);
    a.observe(false,14000);a.observe(false,28999);a.observe({},31000);
    assert(!a.job.active);
    a.observe(false,32000);pump(a);
    assert(radio::writes==6 && a.confirmed==3);
    a.action({Toggle});a.observe(true,34500);
    assert(!a.job.active);
    a.action({On,10});pump(a);
    assert(radio::writes==7 && radio::stations[0].advertised==11 && radio::stations[1].advertised==0);
    a.action({Toggle});pump(a);
    assert(radio::writes==9);
    a.observe(false,35000);a.action({AllOn});pump(a);
    assert(!a.follow.due && radio::writes==12);
    a.action({AllOff});pump(a);
    assert(radio::writes==15 && a.confirmed==3);
    puts("PASS automatic wake/sleep, restart grace, unknown process state, manual override & per-device control");
    a.action({Scan});a.action({AllOn});pump(a);
    assert(radio::writes==18);
    puts("PASS scan interruption and command dispatch");
    DestroyWindow(a.window);
    return 0;
}

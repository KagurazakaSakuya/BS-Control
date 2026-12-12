#pragma once
#include "paint.h"
namespace ui {
struct Row {
    Station s;
    bool saved=false;
    wstring status;
    wstring problem;
    Ink tone=subtle;
    int power=-1;
    wstring name() const {return s.alias.empty()?s.name:s.alias;}
    void show(const wstring& what, Ink tint) {status=what; tone=tint; problem.clear();}
    void observed(const Station& other) {
        s.random=other.random;
        s.signal=other.signal;
        if(other.channel) s.channel=other.channel;
        s.advertised=other.advertised;
        power=other.advertised;
        auto p=advertisedPower(power);
        if (p==Power::Wake) show(L"运行中",green);
        else if (p==Power::Sleep) show(L"休眠中",blue);
        else if (power==9 || power==1) show(L"启动中",amber);
        else show(L"已发现",muted);
    }
};
enum Action {None, Scan, AllOn, AllOff, EnrollAll, Toggle, Login, Quit, Add, On, Off, More, Prev, Next,
            Channel, PickChannel, ApplyChannel, Dismiss};
struct Hit {
    Action a=None;
    Address addr=0;
    bool operator==(const Hit&) const = default;
};
struct Button {
    Hit hit;
    float x,y,w,h;
    bool contains(float a,float b) const {return a>=x && a<x+w && b>=y && b<y+h;}
};
struct Screen {
    vector<Row> rows;
    Follow follow;
    bool login=false, scanning=false, busy=false;
    int page=0;
    Address picker=0;
    int chosen=0;
    bool used(int channel,Address skip=0) const {
        if(channel<1 || channel>16) return false;
        for(auto& r:rows) if(r.s.mac!=skip && r.s.kind==Kind::Lighthouse && r.s.channel==channel) return true;
        return false;
    }
    bool conflict() const {
        for(auto& r:rows) if(used(r.s.channel,r.s.mac)) return true;
        return false;
    }
    bool complete() const {
        int n=0;
        for(auto& r:rows) if(r.s.kind==Kind::Lighthouse) {
            if(!r.s.channel) return false;
            n++;
        }
        return n>1;
    }
    wstring note;
    Ink noteColor=muted;
    Hit hover, down, focus;
    vector<Button> buttons;
    int count() const {return int(std::count_if(rows.begin(),rows.end(),[](auto& r){return r.saved;}));}
    int pages() const {return (std::max)(1,(int(rows.size())+2)/3);}
    Row* find(Address addr) {for(auto& r:rows) if(r.s.mac==addr) return &r;return nullptr;}
    Hit hit(float x,float y) {
        for(auto& b:buttons) if(b.contains(x,y)) return b.hit;
        return {};
    }
    void tab(bool back) {
        if(buttons.empty()) return;
        int n=int(buttons.size());
        for(int i=0;i<n;i++) if(buttons[i].hit==focus) { focus=buttons[(i+n+(back?-1:1))%n].hit;return; }
        focus=buttons[back?n-1:0].hit;
    }
    void paint(HDC dc,float scale) {
        Brushwork p(dc,scale);
        buttons.clear();
        auto area=[&](Action a, float x,float y,float w,float h,Address addr=0)->bool {
            Hit target{a,addr};
            buttons.push_back({target,x,y,w,h});
            return hover==target || down==target;
        };
        auto button=[&](Action a, float x,float y,float w,float h,Ink normal,Ink over,Address id=0, bool enable=true){
            bool hot=enable && area(a,x,y,w,h,id);
            p.box(x,y,w,h,h>=40?11.f:8.f,hot?over:normal);
            if(enable && down==Hit{a,id}) {
                GraphicsPath mask; p.rounded(mask,x,y,w,h,h>=40?11.f:8.f);
                SolidBrush b(color(0x000000,32)); p.g.FillPath(&b,&mask);
            }
        };
        int saved=count(), total=int(rows.size());
        p.text(22,13,145,40,!saved && total?L"发现基站":L"我的基站",23,paper,true);
        p.box(126,22,30,22,10,0x223437);
        p.mid(126,21,30,23,std::to_wstring(saved?saved:total),13,green,true);
        if(conflict() || (complete() && !scanning)) {
            bool bad=conflict();
            p.disc(172,33,3,bad?amber:green);
            p.text(182,20,87,26,bad?L"频道冲突":L"频道无冲突",12.5f,bad?amber:muted);
        }
        if(pages()>1) {
            button(Prev,264,17,30,32,panel,surface);
            p.icon(Symbol::Left,279,33,muted);
            p.mid(294,17,49,32,std::to_wstring(page+1)+L" / "+std::to_wstring(pages()),12,muted);
            button(Next,343,17,30,32,panel,surface);
            p.icon(Symbol::Right,358,33,muted);
        }
        button(Scan,390,15,112,36,scanning?0x213C40:surface,0x314155,0,!busy);
        p.icon(scanning?Symbol::Close:Symbol::Bluetooth,412,33,busy?subtle:scanning?green:paper);
        p.mid(423,15,70,36,scanning?L"停止扫描":L"蓝牙扫描",14,busy?subtle:scanning?green:paper);
        if(!saved && total && pages()==1) {
            button(EnrollAll,22,68,480,46,green,0x91F5D9);
            p.icon(Symbol::Add,197,91,dark);
            p.mid(205,68,139,46,L"添加全部 "+std::to_wstring(total)+L" 台",16,dark,true);
        } else {
            bool can=saved && !busy;
            button(AllOn,22,68,234,46,can?green:surface,0x85F1D4,0,can);
            p.icon(Symbol::Sun,98,91,can?dark:subtle);
            p.mid(110,68,86,46,L"全部唤醒",16,can?dark:subtle,true);
            button(AllOff,268,68,234,46,surface,0x334155,0,can);
            p.icon(Symbol::Moon,344,91,can?blue:subtle);
            p.mid(356,68,86,46,L"全部休眠",16,can?paper:subtle,true);
        }
        p.box(22,130,480,228,15,panel,0x263041);
        if(!total) {
            for(float r:{48.f,65.f,82.f}) {
                Pen pen(color(green,BYTE(60-r*.6f)),1);
                p.g.DrawEllipse(&pen,262-r,211-r*.50f,r*2,r);
            }
            p.device(262,207,green,1.58f);
            p.mid(30,263,464,28,scanning?L"正在查找附近的基站":L"还没有添加基站",17,paper,true);
            p.mid(30,296,464,24,scanning?L"请让基站保持通电，扫描约需 8 秒":L"打开电脑蓝牙，点击右上角的「蓝牙扫描」",13,muted);
        }
        for(int i=0; i<3 && page*3+i<total; ++i) {
            auto& r=rows[page*3+i];
            auto id=r.s.mac;
            float y=130.f+i*76.f;
            if(i) p.line(39,y,485,y,edge,1.f);
            p.device(61,y+38,r.tone);
            p.text(99,y+11,161,27,r.name(),15.5f,paper,true,StringAlignmentNear,r.s.alias.empty());
            p.signal(100,y+55,r.s.signal);
            p.text(122,y+37,27,24,r.s.kind==Kind::Vive?L"1.0":L"2.0",12.5f,muted);
            if(r.s.kind==Kind::Lighthouse) {
                bool bad=used(r.s.channel,id);
                bool can=r.saved && !busy;
                bool over=can && area(Channel,148,y+35,112,30,id);
                Ink tint=bad?amber:can?blue:muted;
                float w=bad?106.f:80.f;
                p.box(149,y+38,w,23,6,bad?0x422F27:over?0x334765:0x223046);
                wstring ch=r.s.channel?L"频道 "+std::to_wstring(r.s.channel):L"选频道";
                if(bad)ch+=L" 冲突";
                p.mid(149,y+37,w-(can?13.f:0.f),24,ch,12.5f,tint);
                if(can) {
                    p.line(149+w-18,y+48,149+w-14,y+52,tint,1.3f);
                    p.line(149+w-14,y+52,149+w-10,y+48,tint,1.3f);
                }
            } else p.text(150,y+37,105,24,L"·  HTC VIVE",12.5f,muted);
            if(r.saved) {
                p.disc(268,y+38,3.3f,r.tone);
                p.text(279,y+24,71,28,r.status.empty()?L"未扫描":r.status,13,r.tone);
                for(int k=0;k<2;k++){
                    float x=351+56.f*k;
                    button(k?Off:On,x,y+21,50,34,surface,0x36465C,id,!busy);
                    p.mid(x,y+21,50,34,k?L"休眠":L"唤醒",13.5f,busy?subtle:(k?blue:green));
                }
                bool hot=area(More,461,y+17,36,42,id);
                p.icon(Symbol::More,478,y+38,hot?paper:muted);
            } else {
                p.text(267,y+24,90,28,L"附近的基站",13,muted);
                button(Add,392,y+21,88,34,0x213F40,0x295252,id);
                p.icon(Symbol::Add,413,y+38,green);
                p.mid(425,y+21,43,34,L"添加",14,green);
            }
        }
        p.box(22,374,480,77,14,panel,0x263041);
        p.box(39,392,42,41,12,0x263449);
        p.icon(Symbol::Link,60,412,blue);
        p.text(96,385,128,27,L"跟随 SteamVR",15,paper,true);
        wstring vr=!follow.known?L"检测中":follow.running?L"运行中":L"未运行";
        p.box(216,389,56,20,9,follow.running?0x203D3B:0x2A3444);
        p.mid(216,388,56,21,vr,11.5f,follow.running?green:muted);
        p.text(96,413,320,25,!follow.enabled?L"仅手动控制已添加的基站":
               follow.due?L"等待休眠，重启 SteamVR 将自动取消":L"启动时唤醒，退出 15 秒后休眠",13,muted);
        bool hot=area(Toggle,28,378,468,69);
        p.box(436,400,46,25,12.5f,follow.enabled?(hot?0x96F7DD:green):(hot?0x61748D:0x47566B));
        p.disc(follow.enabled?469.5f:448.5f,412.5f,9.3f,follow.enabled?dark:paper);
        bool highlight=area(Login,20,456,178,42);
        p.box(24,470,15,15,4,login?green:bg,login?green:highlight?paper:subtle);
        if(login) p.icon(Symbol::Check,31.5f,477.5f,dark);
        p.text(48,463,164,29,L"登录时启动",13.5f,highlight?paper:muted);
        bool leave=area(Quit,409,457,95,41);
        p.text(403,463,97,29,L"退出程序",13.5f,leave?paper:muted,false,StringAlignmentFar);
        p.line(0,502,width,502,edge,1);
        p.disc(28,518,3,note.empty()?subtle:noteColor);
        p.text(40,504,465,27,note.empty()?L"关闭窗口后，将在系统托盘继续运行":note,12.5f,note.empty()?muted:noteColor);
        if(auto r=find(picker);r && picker) {
            buttons.clear();
            SolidBrush veil(color(0x060A11,202));
            p.g.FillRectangle(&veil,0,0,width,height);
            p.box(62,49,400,436,18,panel,0x3A4A5D);
            p.text(85,65,300,33,L"切换频道",20,paper,true);
            p.text(85,100,352,22,r->s.name+L"   ·   当前频道 "+(r->s.channel?std::to_wstring(r->s.channel):L"未知"),13,muted);
            for(int n=1;n<=16;n++) {
                float x=85+90.f*((n-1)%4),y=138+58.f*((n-1)/4);
                bool current=n==r->s.channel, taken=used(n,picker), selected=chosen==n && !taken && !current;
                bool over=!current && !taken && area(PickChannel,x,y,82,50,Address(n));
                Ink tint=taken?amber:current?blue:selected?green:paper;
                p.box(x,y,82,50,8,taken?0x342B28:selected?0x183B38:over?0x354962:surface,
                      selected?green:current?blue:0);
                p.mid(x,y+2,82,25,std::to_wstring(n),16,tint,true);
                p.mid(x,y+25,82,21,current?(taken?L"当前冲突":L"当前"):taken?L"已占用":selected?L"已选择":L"可选",
                      11.5f,taken || current || selected?tint:muted);
            }
            p.text(85,371,360,25,L"切换可能短暂影响定位。确认后会再次检查占用。",13,muted);
            button(Dismiss,85,411,110,46,surface,0x334055);
            p.mid(85,411,110,46,L"取消",14,paper);
            bool ready=chosen && !used(chosen);
            button(ApplyChannel,205,411,232,46,ready?green:surface,0x91F5D9,0,ready);
            p.mid(205,411,232,46,ready?L"确认切换到频道 "+std::to_wstring(chosen):L"请选择空闲频道",
                14,ready?dark:muted,true);
        }
        if(focus.a) for(auto& b:buttons) if(b.hit==focus) {
            Pen outline(color(blue),1.5f);
            GraphicsPath path; p.rounded(path,b.x-1,b.y-1,b.w+2,b.h+2,10);
            p.g.DrawPath(&outline,&path);
        }
    }
};
}

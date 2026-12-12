#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <objidl.h>
#include "local.h"
#include "jobs.h"
#include "view.h"
#pragma comment(lib,"dwmapi.lib")
using namespace ui;
constexpr auto className=L"BSControl.Window.1";
constexpr auto caption=L"BS Control";
constexpr UINT trayMessage=WM_APP+16, reopen=WM_APP+15, requestExit=WM_APP+14;
const UINT trayRestart=RegisterWindowMessageW(L"TaskbarCreated");
inline LPARAM asLong(void* p){return reinterpret_cast<LPARAM>(p);}
static INT_PTR CALLBACK editBox(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    auto s=reinterpret_cast<Station*>(GetWindowLongPtrW(w,DWLP_USER));
    if(msg==WM_INITDIALOG) {
        s=reinterpret_cast<Station*>(lp);
        SetWindowLongPtrW(w,DWLP_USER,lp);
        SetDlgItemTextW(w,110,(s->name+L"     "+macText(s->mac)).c_str());
        SetDlgItemTextW(w,112,s->alias.c_str());
        SendDlgItemMessageW(w,112,EM_SETLIMITTEXT,18,0);
        if(s->kind==Kind::Vive) {
            if(s->label) SetDlgItemTextW(w,114,hexCode(s->label,8).c_str());
            SendDlgItemMessageW(w,114,EM_SETLIMITTEXT,8,0);
        } else {
            ShowWindow(GetDlgItem(w,114),SW_HIDE);
            SetDlgItemTextW(w,113,L"新名称仅在这台电脑上显示。");
        }
        return TRUE;
    }
    if(msg==WM_COMMAND && s) {
        if(LOWORD(wp)==IDOK) {
            wchar_t alias[32]{},id[16]{};
            GetDlgItemTextW(w,112,alias,32);GetDlgItemTextW(w,114,id,16);
            if(id[0] && (!hexDigits(id,8,8) || !_wcsicmp(id,L"FFFFFFFF") || !wcstoul(id,nullptr,16))) {
                MessageBoxW(w,L"请输入基站背面 8 位十六进制 ID，或留空。",caption,MB_ICONINFORMATION);return TRUE;
            }
            s->label=wcstoul(id,nullptr,16);
            s->alias=alias;
            if(s->alias.find_first_not_of(L" ")==wstring::npos) s->alias.clear();
            EndDialog(w,IDOK);return TRUE;
        }
        if(LOWORD(wp)==IDCANCEL) { EndDialog(w,IDCANCEL);return TRUE; }
    }
    return FALSE;
}

struct App : Screen {
    HWND window=nullptr;
    float scale=1;
    jobs::Runner job;
    std::optional<jobs::Task> pending;
    std::set<Address> found;
    NOTIFYICONDATAW tray{};
    bool inTray=false, closing=false, said=false, dirty=false, warned=false;
    int sent=0, confirmed=0, failures=0;
    wstring lastError;
    uint64_t lastScan=0, clearAfter=0, nextCheck=0;
    void update(){InvalidateRect(window,nullptr,FALSE);}
    void say(wstring messageText, Ink tone=muted, int seconds=9) {
        note=std::move(messageText);noteColor=tone;
        clearAfter=seconds ? GetTickCount64()+seconds*1000ull : 0;
        update();
    }
    void save() {
        vector<Station> items;
        for(auto& r:rows) if(r.saved) items.push_back(r.s);
        dirty=!config::save(items,follow.enabled);
        if(dirty) say(L"设置未能保存，请检查本地文件夹权限",amber,0);
    }
    void setupTray() {
        tray={};tray.cbSize=sizeof(tray);tray.hWnd=window;tray.uID=1;
        tray.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
        tray.hIcon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1));
        tray.uCallbackMessage=trayMessage;
        wcscpy_s(tray.szTip,L"BS Control · SteamVR 基站助手");
        inTray=Shell_NotifyIconW(NIM_ADD,&tray)!=0;
    }
    void tip(const wstring& messageText) {
        if(!inTray) return;
        auto n=tray;n.uFlags=NIF_INFO;
        wcscpy_s(n.szInfoTitle,L"BS Control");
        wcsncpy_s(n.szInfo,messageText.c_str(),_TRUNCATE);
        n.dwInfoFlags=NIIF_INFO|NIIF_NOSOUND;
        Shell_NotifyIconW(NIM_MODIFY,&n);
    }
    void init(HWND h) {
        window=h;
        scale=GetDpiForWindow(h)/96.f;
        BOOL yes=TRUE;
        DwmSetWindowAttribute(h,20,&yes,sizeof(yes));
        COLORREF c=RGB(16,21,29);DwmSetWindowAttribute(h,35,&c,sizeof(c));
        vector<Station> items;
        if(!config::load(items,follow.enabled)) {
            follow.enabled=false;
            say(L"读取设置失败，已暂停自动控制",amber,0);
        }
        for(auto& s:items) rows.push_back(Row{s,true});
        login=config::startsAtLogin();
        setupTray();
        SetTimer(window,1,2500,nullptr);
    }
    void begin(jobs::Task task) {
        if(!task.refresh) {picker=0;chosen=0;focus={};down={};}
        sent=confirmed=failures=0;
        lastError.clear();
        scanning=!task.command && !task.channel;
        busy=!scanning;
        if(task.refresh) {
            found.clear();
        } else if(scanning) {
            found.clear();
            rows.erase(std::remove_if(rows.begin(),rows.end(),[](auto& r){return !r.saved;}),rows.end());
            page=0;
            for(auto& r:rows) {r.s.signal=0;r.s.channel=0;r.show(L"查找中",muted);}
            say(L"正在扫描附近的蓝牙基站…",blue,0);
        } else if(task.channel) {
            say(L"正在复查频道 "+std::to_wstring(task.channel)+L" 是否空闲…",blue,0);
        } else {
            for(auto& s:task.targets) if(auto r=find(s.mac)) r->show(L"等待中",muted);
            say((task.automatic?L"SteamVR 联动 · ":wstring())+
                (task.command==Power::Wake?L"正在唤醒基站…":L"正在让基站休眠…"),blue,0);
        }
        job.start(window,std::move(task));
    }
    void schedule(jobs::Task task) {
        if(closing) return;
        if(!job.active) {begin(std::move(task)); return;}
        if(!task.command && busy) return;
        if(task.automatic && pending && !pending->automatic && (pending->command || pending->channel)) return;
        if(pending && task.command && task.command==pending->command && task.automatic && pending->automatic) {
            for(auto& s:task.targets) {
                auto& q=pending->targets;
                if(std::none_of(q.begin(),q.end(),[&](auto& x){return x.mac==s.mac;})) q.push_back(s);
            }
        } else pending=std::move(task);
        if(!busy || job.current.automatic) job.stop=true;
    }
    void power(Power command,bool automatic=false,Address id=0) {
        jobs::Task task{{},command,automatic};
        for(auto& r:rows) if(r.saved && (!id || id==r.s.mac)) task.targets.push_back(r.s);
        if(task.targets.empty())return;
        if(!automatic) follow.due=0;
        schedule(std::move(task));
    }
    void tick() {
        if(closing) return;
        if(clearAfter && clearAfter<=GetTickCount64()) say(L"",muted,0);
        if(!follow.enabled && !IsWindowVisible(window)) return;
        observe(steamRunning(),GetTickCount64());
        if(!job.active && !picker && nextCheck && GetTickCount64()>=nextCheck &&
           GetForegroundWindow()==window && IsWindowEnabled(window) && !down.a) {
            jobs::Task refresh;
            refresh.refresh=true;
            schedule(std::move(refresh));
        }
    }
    void observe(std::optional<bool> vr, uint64_t now) {
        auto active=follow.running, known=follow.known;
        auto due=follow.due;
        if(auto p=follow.observe(vr,now)) power(*p,true);
        if(active!=follow.running || known!=follow.known || due!=follow.due) update();
    }
    void show() {
        ShowWindow(window,SW_RESTORE);
        SetForegroundWindow(window);
        tick();
        if(!job.active && !picker && (!lastScan || GetTickCount64()-lastScan>30000) && (noteColor!=amber || warned)) schedule({});
    }
    void hide() {
        if(!inTray) {setupTray();if(!inTray) {ShowWindow(window,SW_MINIMIZE);return;}}
        ShowWindow(window,SW_HIDE);
        if(scanning && !pending) job.stop=true;
        if(!said) { said=true;tip(L"窗口已收起，右键托盘图标可以控制基站或退出。"); }
    }
    void quit() {
        if(closing) return;
        if(dirty) save();
        if(job.active) {
            closing=true; pending.reset();job.stop=true;
            say(L"正在结束蓝牙任务…",muted,0);
        } else DestroyWindow(window);
    }
    void finish(const wstring& error) {
        bool canceled=job.stop;
        bool wasScan=scanning;
        job.finish();
        nextCheck=GetTickCount64()+60000;
        scanning=false;busy=false;
        if(closing) {DestroyWindow(window);return;}
        for(auto& r:rows)
            if(r.status==L"查找中" || r.status==L"等待中" || r.status==L"连接中")
                r.show(canceled?L"未确认":L"未发现",subtle);
        if(pending) {
            auto task=std::move(*pending);
            pending.reset();
            if(task.command) {
                std::erase_if(task.targets,[&](auto& s){auto row=find(s.mac);return !row || !row->saved;});
                if(task.targets.empty()) {say(L"");return;}
            }
            begin(std::move(task));return;
        }
        if(canceled) {say(L"任务已停止");return;}
        if(job.current.refresh && error.empty()) {
            for(auto& r:rows) if(!found.count(r.s.mac)) {
                r.s.signal=0;r.s.channel=0;r.show(L"未发现",subtle);
            }
            std::erase_if(rows,[&](auto& r){return !r.saved && !found.count(r.s.mac);});
            page=(std::min)(page,pages()-1);
        }
        bool collision=conflict();
        bool report=collision && !warned;
        warned=collision;
        if(!error.empty()) {say(error,amber,0);}
        else if(job.current.channel) {
            say(L"已确认新频道 "+std::to_wstring(job.current.channel)+
                (collision?L"，其他基站仍有频道冲突":L""),collision?amber:green);
        }
        else if(collision && !failures) say(L"检测到频道冲突 · 添加基站后，点击橙色频道即可切换",amber,0);
        else if(wasScan) {
            lastScan=GetTickCount64();
            if(found.empty()) say(L"未发现基站，请检查蓝牙、基站电源和距离后重试",amber,0);
            else if(int(rows.size())>count()) say(L"发现 "+std::to_wstring(found.size())+L" 台基站，请添加你要管理的设备",muted,0);
            else if(found.size()<rows.size()) say(L"部分基站未发现，频道检测不完整",amber);
            else say(L"扫描完成，发现 "+std::to_wstring(found.size())+L" 台基站 · 显示最近扫描状态",green);
        } else if(failures) {
            say(std::to_wstring(failures)+L" 台失败 · "+lastError,amber,0);
        } else {
            bool wake=job.current.command==Power::Wake;
            auto n=int(job.current.targets.size());
            if(confirmed==n) say(std::to_wstring(n)+(wake?L" 台基站已确认运行":L" 台基站已确认休眠"),green);
            else {
                bool vive=std::any_of(job.current.targets.begin(),job.current.targets.end(),[](auto& s){return s.kind==Kind::Vive;});
                if(vive && !wake) say(L"指令已发送，1.0 基站可能需要约 60 秒才会休眠",muted,18);
                else say(L"指令已发送，已确认 "+std::to_wstring(confirmed)+L" / "+std::to_wstring(n)+L" 台，可重新扫描核实",muted,15);
            }
        }
        if(noteColor==amber && !IsWindowVisible(window) && (report || !collision || failures || !error.empty())) tip(note);
    }
    void event(jobs::Event& e) {
        using T=jobs::Type;
        if(e.type==T::End) {finish(e.text);return;}
        if(job.stop || closing)return;
        bool wake=job.current.command==Power::Wake;
        if(e.type==T::Checking){
            busy=false; job.checking=true;
            say(L"已发送 "+std::to_wstring(sent)+L" 条指令，正在通过蓝牙广播确认状态…",blue,0);
            return;
        }
        auto& s=e.device;
        auto r=find(s.mac);
        if(e.type==T::Found) {
            if(scanning || job.current.channel || !r || !r->saved) {
                found.insert(s.mac);
                if(!r && rows.size()<60) {rows.push_back(Row{s,false});r=&rows.back();}
                if(!r || _wcsicmp(r->s.name.c_str(),s.name.c_str())!=0) return;
                if(abs(r->s.signal-s.signal)<6 && r->s.advertised==s.advertised && r->s.channel==s.channel
                   && !r->status.empty() && r->problem.empty()) return;
                r->observed(s);
            } else if(r) {
                r->s.signal=s.signal;
                if(s.channel)r->s.channel=s.channel;
                if(std::none_of(job.current.targets.begin(),job.current.targets.end(),[&](auto& t){return s.mac==t.mac;}))
                    r->observed(s);
            }
        } else if(r) {
            switch(e.type) {
            case T::Changed:r->s.channel=s.channel;break;
            case T::Unverified:r->s.channel=0;break;
            case T::Working:
                if(job.current.channel) say(L"正在切换到频道 "+std::to_wstring(job.current.channel)+L" 并核对结果…",blue,0);
                else r->show(L"连接中",blue);
                break;
            case T::Failed: r->show(L"失败",amber); r->problem=lastError=e.text;failures++;break;
            case T::Sent: r->show(wake?L"唤醒已发":L"休眠已发",blue);sent++;break;
            case T::Confirmed: r->show(wake?L"运行中":L"休眠中",wake?green:blue);confirmed++;break;
            default:break;
            }
        }
        update();
    }
    void enroll(Address id) {
        jobs::Task task{{},Power::Wake,true};
        for(auto& r:rows) if(!r.saved && (!id || id==r.s.mac)) {
            r.saved=true;task.targets.push_back(r.s);
        }
        if(task.targets.empty()) return;
        say(L"已添加 "+std::to_wstring(task.targets.size())+L" 台基站",green);
        save();
        if(follow.enabled && follow.running) schedule(std::move(task));
    }
    UINT popup(HMENU menu) {
        POINT pt;GetCursorPos(&pt);
        SetForegroundWindow(window);
        UINT result=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,window,nullptr);
        DestroyMenu(menu);
        PostMessageW(window,WM_NULL,0,0);
        return result;
    }
    void more(Address id) {
        auto r=find(id);if(!r || !r->saved) return;
        HMENU menu=CreatePopupMenu();
        if(!r->problem.empty()) AppendMenuW(menu,MF_DISABLED,0,r->problem.c_str());
        if(r->s.kind==Kind::Lighthouse) AppendMenuW(menu,MF_STRING,3,L"切换频道…");
        AppendMenuW(menu,MF_STRING,1,L"基站设置与重命名");
        AppendMenuW(menu,MF_STRING,2,L"移除基站");
        UINT cmd=popup(menu);
        r=find(id);
        if(!r || busy || !r->saved) return;
        if(cmd==3) {action({Channel,id});return;}
        if(cmd==1) {
            Station s=r->s;
            if(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(101),window,editBox,asLong(&s))==IDOK) {
                if((r=find(id)) && r->saved) {r->s.alias=s.alias;r->s.label=s.label;save();update();}
            }
        } else if(cmd==2) {
            if(MessageBoxW(window,(L"从管理列表移除 "+r->name()+L"？基站当前电源状态将保持不变。").c_str(),
                           caption,MB_ICONQUESTION|MB_YESNO|MB_DEFBUTTON2)==IDYES && !busy) {
                std::erase_if(rows,[&](auto& a){return a.s.mac==id;});
                page=(std::min)(page,pages()-1);
                say(L"已移除基站，重新扫描可再次添加");save();
            }
        }
    }
    void action(Hit h) {
        if(closing) return;
        switch(h.a) {
        case Channel:{
            auto r=find(h.addr);
            if(!busy && r && r->saved && r->s.kind==Kind::Lighthouse) {
                picker=h.addr;chosen=0;hover=focus=down={};
            }
            break;
        }
        case PickChannel:
            if(picker && h.addr>=1 && h.addr<=16 && !used(int(h.addr)))chosen=int(h.addr);
            break;
        case Dismiss:picker=0;chosen=0;hover=focus=down={};break;
        case ApplyChannel:{
            auto r=find(picker);
            if(!busy && r && r->saved && chosen>0 && chosen<=16 && !used(chosen)) {
                jobs::Task request{{r->s},{},false,chosen};
                picker=0;chosen=0;hover=focus=down={};
                schedule(std::move(request));
            }
            break;
        }
        case Scan: if(!busy) {if(scanning)job.stop=true;else schedule({});} break;
        case AllOn: case On: case AllOff: case Off:
            if(!busy) power(h.a==AllOn || h.a==On ? Power::Wake : Power::Sleep,false,h.addr);
            break;
        case EnrollAll: case Add: enroll(h.addr);break;
        case Toggle:
            if(auto command=follow.toggle()) power(*command,true);
            if(!follow.enabled) {
                if(pending && pending->automatic)pending.reset();
                if(job.active && job.current.automatic)job.stop=true;
            }
            save();break;
        case Login:
            if(config::changeStartup(!login)) {
                login=config::startsAtLogin();
                say(login?L"登录后将自动启动，并收进系统托盘":L"已关闭登录时启动");
            } else say(L"无法保存启动项，请检查权限或程序路径长度",amber);
            break;
        case More:if(!busy)more(h.addr);break;
        case Prev:case Next:if(!picker)page=(page+pages()+(h.a==Prev?-1:1))%pages();focus={};break;
        case Quit:quit();return;
        default:return;
        }
        update();
    }
    void trayPopup() {
        HMENU menu=CreatePopupMenu();
        AppendMenuW(menu,MF_STRING,100,L"打开 BS Control");
        SetMenuDefaultItem(menu,100,FALSE);
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        UINT flag=MF_STRING|((busy || !count())?MF_GRAYED:0);
        AppendMenuW(menu,flag,AllOn,L"全部唤醒");
        AppendMenuW(menu,flag,AllOff,L"全部休眠");
        AppendMenuW(menu,MF_STRING|(follow.enabled?MF_CHECKED:0),Toggle,L"跟随 SteamVR");
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        AppendMenuW(menu,MF_STRING,Quit,L"退出程序");
        UINT cmd=popup(menu);
        if(cmd==100) show(); else if(cmd) action({Action(cmd)});
    }
    void mouse(LPARAM lp,UINT msg) {
        auto h=hit(GET_X_LPARAM(lp)/scale,GET_Y_LPARAM(lp)/scale);
        if(hover!=h) {
            hover=h;update();
            TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,window,0};TrackMouseEvent(&t);
        }
        SetCursor(LoadCursorW(nullptr,h.a?IDC_HAND:IDC_ARROW));
        if(msg==WM_LBUTTONDOWN) {SetCapture(window);focus={};down=h;update();}
        if(msg==WM_LBUTTONUP) {
            bool clicked=h==down; down={};ReleaseCapture();update();if(clicked)action(h);
        }
    }
    void draw() {
        PAINTSTRUCT ps{};HDC dc=BeginPaint(window,&ps);
        RECT rc;GetClientRect(window,&rc);
        HDC buffer=CreateCompatibleDC(dc);
        HBITMAP bitmap=CreateCompatibleBitmap(dc,rc.right,rc.bottom);
        auto old=SelectObject(buffer,bitmap);
        paint(buffer,scale);
        BitBlt(dc,0,0,rc.right,rc.bottom,buffer,0,0,SRCCOPY);
        SelectObject(buffer,old);DeleteObject(bitmap);DeleteDC(buffer);EndPaint(window,&ps);
    }
};
static App* app=nullptr;
constexpr DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
static RECT sizeFor(UINT dpi) {
    RECT rc{0,0,MulDiv(ui::width,dpi,96),MulDiv(ui::height,dpi,96)};
    AdjustWindowRectExForDpi(&rc,style,FALSE,0,dpi);
    return {0,0,rc.right-rc.left,rc.bottom-rc.top};
}
static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==trayRestart && app->window) {app->setupTray();return 0;}
    switch(msg) {
    case WM_CREATE:app->init(h);return 0;
    case WM_CLOSE:app->hide();return 0;
    case WM_SYSCOMMAND:if((wp&0xfff0)==SC_MINIMIZE){if(app->inTray){app->hide();return 0;}}break;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:app->draw();return 0;
    case WM_TIMER:if(wp==1)app->tick();return 0;
    case WM_DPICHANGED:{
        auto rect=reinterpret_cast<RECT*>(lp);
        app->scale=LOWORD(wp)/96.f;
        auto size=sizeFor(LOWORD(wp));
        SetWindowPos(h,nullptr,rect->left,rect->top,size.right,size.bottom,SWP_NOZORDER|SWP_NOACTIVATE);
        app->update();return 0;
    }
    case WM_LBUTTONDOWN:case WM_LBUTTONUP:case WM_MOUSEMOVE:app->mouse(lp,msg);return 0;
    case WM_MOUSELEAVE:app->hover={};app->update();return 0;
    case WM_CAPTURECHANGED:app->down={};app->update();return 0;
    case WM_MOUSEWHEEL:if(app->pages()>1)app->action({GET_WHEEL_DELTA_WPARAM(wp)>0?Prev:Next});return 0;
    case WM_KEYDOWN:
        if(wp==VK_TAB) {app->tab(GetKeyState(VK_SHIFT)<0);app->update();}
        if(wp==VK_RETURN || wp==VK_SPACE) {if(!(lp&(1<<30)))app->action(app->focus);}
        if(wp==VK_ESCAPE){if(app->picker)app->action({Dismiss});else app->hide();}
        if(wp==VK_F5 && !app->scanning && !app->picker)app->action({Scan});
        if(wp==VK_NEXT || wp==VK_PRIOR)app->action({wp==VK_NEXT?Next:Prev});
        return 0;
    case reopen:app->show();return 0;
    case requestExit:app->quit();return 0;
    case trayMessage:
        if(lp==WM_LBUTTONUP || lp==NIN_BALLOONUSERCLICK)app->show();
        else if(lp==WM_RBUTTONUP)app->trayPopup();
        return 0;
    case jobs::message: {
        std::unique_ptr<jobs::Event> e(reinterpret_cast<jobs::Event*>(lp));
        if(e)app->event(*e);
        return 0;
    }
    case WM_DESTROY:Shell_NotifyIconW(NIM_DELETE,&app->tray);KillTimer(h,1);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,msg,wp,lp);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR args,int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if(!_wcsicmp(args,L"--exit")) {
        if(auto h=FindWindowW(className,nullptr)) PostMessageW(h,requestExit,0,0);
        return 0;
    }
    HANDLE lock=CreateMutexW(nullptr,FALSE,L"Local\\BSControl.SingleInstance.1");
    if(lock && GetLastError()==ERROR_ALREADY_EXISTS) {
        auto h=FindWindowW(className,nullptr);
        if(h && !wcsstr(args,L"--tray")) {
            DWORD pid=0;GetWindowThreadProcessId(h,&pid); AllowSetForegroundWindow(pid);
            PostMessageW(h,reopen,0,0);
        }
        CloseHandle(lock);return 0;
    }
    ULONG_PTR token;
    Gdiplus::GdiplusStartupInput in;
    if(Gdiplus::GdiplusStartup(&token,&in,nullptr)!=Gdiplus::Ok)return 1;
    App state;app=&state;
    WNDCLASSW wc{};wc.hInstance=instance;wc.lpszClassName=className;wc.lpfnWndProc=proc;
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if(!RegisterClassW(&wc))return 2;
    auto size=sizeFor(GetDpiForSystem());
    RECT a{};SystemParametersInfoW(SPI_GETWORKAREA,0,&a,0);
    auto h=CreateWindowExW(0,className,caption,style,(a.right+a.left-size.right)/2,
        (std::max)(a.top,(a.bottom+a.top-size.bottom)/2),size.right,size.bottom,nullptr,nullptr,instance,nullptr);
    if(!h)return 3;
    if(wcsstr(args,L"--tray") && state.inTray && state.count())state.tick();else state.show();
    MSG m{};
    while(GetMessageW(&m,nullptr,0,0)>0){TranslateMessage(&m);DispatchMessageW(&m);}
    Gdiplus::GdiplusShutdown(token);
    if(lock)CloseHandle(lock);
    return 0;
}

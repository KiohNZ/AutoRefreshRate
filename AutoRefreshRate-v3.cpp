// Auto Refresh Rate v3.0 - native Windows display mode selector.
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <string>
#include <tuple>
#include <vector>
#include <cwchar>
#include <cstdlib>
#include <utility>

namespace {
constexpr wchar_t title[] = L"Auto Refresh Rate v3.0";
constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t runValue[] = L"AutoRefreshRate120to144";
constexpr wchar_t configKey[] = L"Software\\AutoRefreshRate";
constexpr wchar_t mutexName[] = L"Local\\AutoRefreshRate120to144.Mutex";
constexpr wchar_t eventName[] = L"Local\\AutoRefreshRate120to144.Stop";
constexpr UINT_PTR previewTimer = 1, refreshTimer = 2;
constexpr DWORD maxDelay = 1440; // minutes
struct Mode {
    DWORD width{}, height{}, hz{}, flags{}, bpp{};
    bool operator==(const Mode& o) const {
        return std::tie(width,height,hz,flags,bpp) ==
               std::tie(o.width,o.height,o.hz,o.flags,o.bpp);
    }
};
struct Config {
    DWORD version{3};
    wchar_t monitor[256]{};
    Mode startup{}, target{};
    DWORD delayMinutes{5};
};
struct Display {
    std::wstring device, identity, label;
    bool primary{};
};
struct Resolution { DWORD w{}, h{}; };
HINSTANCE instance{};
HWND window{}, monitorBox{}, currentLabel{}, startRes{}, startHz{}, targetRes{},
    targetHz{}, delayEdit{}, statusLabel{}, saveButton{}, disableButton{},
    testStart{}, testTarget{}, keepButton{}, revertButton{};
std::vector<Display> displays;
std::vector<Mode> modes, startRates, targetRates;
std::vector<Resolution> resolutions;
Config configured{}, pending{};
bool hasConfig{}, runAfter{}, preview{};
Display previewDisplay;
Mode previewOriginal{}, previewRequested{};
ULONGLONG previewUntil{};
std::vector<HWND> settingsControls;
int dpi = 96;

void message(const std::wstring& s, UINT flags = MB_ICONERROR) {
    MessageBoxW(window, s.c_str(), title, MB_OK | flags);
}
std::wstring num(DWORD n) { return std::to_wstring(n); }
std::wstring resolutionText(DWORD w, DWORD h) { return num(w) + L" x " + num(h); }
std::wstring modeText(const Mode& m) {
    return resolutionText(m.width,m.height) + L"  @  " + num(m.hz) + L" Hz" +
        ((m.flags & DM_INTERLACED) ? L" (interlaced)" : L"");
}
bool valid(const Mode& m) { return m.width && m.height && m.hz > 1 && m.bpp; }
Mode fromDev(const DEVMODEW& d) {
    return {d.dmPelsWidth,d.dmPelsHeight,d.dmDisplayFrequency,d.dmDisplayFlags,d.dmBitsPerPel};
}
bool getMode(const Display& d, DWORD index, DEVMODEW& m) {
    m = {};
    m.dmSize = sizeof(m);
    return EnumDisplaySettingsExW(d.device.c_str(), index, &m, 0) != FALSE;
}
bool currentMode(const Display& d, Mode& out) {
    DEVMODEW m{};
    if (!getMode(d, ENUM_CURRENT_SETTINGS, m)) return false;
    out = fromDev(m); return valid(out);
}
std::vector<Display> enumerateDisplays() {
    std::vector<Display> out;
    for (DWORD i=0;;++i) {
        DISPLAY_DEVICEW adapter{}; adapter.cb=sizeof(adapter);
        if (!EnumDisplayDevicesW(nullptr,i,&adapter,0)) break;
        if (!(adapter.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) ||
            (adapter.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER)) continue;
        DISPLAY_DEVICEW monitor{}; monitor.cb=sizeof(monitor);
        const bool found=EnumDisplayDevicesW(adapter.DeviceName,0,&monitor,EDD_GET_DEVICE_INTERFACE_NAME)!=FALSE;
        Display d;
        d.device=adapter.DeviceName;
        d.primary=(adapter.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE)!=0;
        d.identity=found && monitor.DeviceID[0] ? monitor.DeviceID : adapter.DeviceName;
        d.label=found && monitor.DeviceString[0] ? monitor.DeviceString : adapter.DeviceString;
        d.label += L" - "; d.label += adapter.DeviceName;
        if (d.primary) d.label+=L" (primary)";
        out.push_back(std::move(d));
    }
    return out;
}
bool findDisplay(const std::wstring& identity, Display& out) {
    const auto all=enumerateDisplays();
    auto first=std::find_if(all.begin(),all.end(),[&](const Display& d){return d.identity==identity;});
    if(first==all.end()) return false;
    // Ambiguous monitor identity is never used automatically.
    if(std::count_if(all.begin(),all.end(),[&](const Display& d){return d.identity==identity;}) != 1) return false;
    out=*first; return true;
}
std::vector<Mode> enumerateModes(const Display& d) {
    std::vector<Mode> out;
    DEVMODEW current{}, candidate{};
    if(!getMode(d,ENUM_CURRENT_SETTINGS,current)) return out;
    for(DWORD i=0;getMode(d,i,candidate);++i) {
        const Mode m=fromDev(candidate);
        // Keep the active colour depth and orientation; never request raw/unsupported modes.
        if(!valid(m) || m.bpp!=current.dmBitsPerPel ||
            candidate.dmDisplayOrientation!=current.dmDisplayOrientation) continue;
        out.push_back(m);
    }
    std::sort(out.begin(),out.end(),[](const Mode& a,const Mode& b){
        return std::tie(a.width,a.height,a.hz,a.flags,a.bpp)<std::tie(b.width,b.height,b.hz,b.flags,b.bpp);
    });
    out.erase(std::unique(out.begin(),out.end()),out.end());
    return out;
}
bool findMode(const Display& d, const Mode& wanted, DEVMODEW& found) {
    DEVMODEW current{}, m{};
    if(!valid(wanted) || !getMode(d,ENUM_CURRENT_SETTINGS,current)) return false;
    for(DWORD i=0;getMode(d,i,m);++i) {
        if(fromDev(m)==wanted && m.dmDisplayOrientation==current.dmDisplayOrientation &&
           m.dmBitsPerPel==current.dmBitsPerPel) {
            found=m;
            found.dmFields=DM_PELSWIDTH|DM_PELSHEIGHT|DM_DISPLAYFREQUENCY|DM_BITSPERPEL|DM_DISPLAYFLAGS;
            return true;
        }
    }
    return false;
}
bool testMode(const Display& d,const Mode& m) {
    DEVMODEW candidate{};
    return findMode(d,m,candidate) &&
        ChangeDisplaySettingsExW(d.device.c_str(),&candidate,nullptr,CDS_TEST,nullptr)==DISP_CHANGE_SUCCESSFUL;
}
bool applyMode(const Display& d,const Mode& wanted,const DWORD flags) {
    DEVMODEW candidate{};
    if(!findMode(d,wanted,candidate) ||
        ChangeDisplaySettingsExW(d.device.c_str(),&candidate,nullptr,CDS_TEST,nullptr)!=DISP_CHANGE_SUCCESSFUL)
        return false;
    if(ChangeDisplaySettingsExW(d.device.c_str(),&candidate,nullptr,flags,nullptr)!=DISP_CHANGE_SUCCESSFUL)
        return false;
    Mode actual{};
    return currentMode(d,actual) && actual==wanted;
}
bool enabled() {
    HKEY k{};
    if(RegOpenKeyExW(HKEY_CURRENT_USER,runKey,0,KEY_QUERY_VALUE,&k)!=ERROR_SUCCESS) return false;
    const LONG r=RegQueryValueExW(k,runValue,nullptr,nullptr,nullptr,nullptr);
    RegCloseKey(k); return r==ERROR_SUCCESS;
}
void cancelPending() {
    HANDLE e=OpenEventW(EVENT_MODIFY_STATE,FALSE,eventName);
    if(e){SetEvent(e);CloseHandle(e);}
}
bool disable() {
    HKEY k{};
    LONG r=RegOpenKeyExW(HKEY_CURRENT_USER,runKey,0,KEY_SET_VALUE,&k);
    if(r==ERROR_SUCCESS) {r=RegDeleteValueW(k,runValue);RegCloseKey(k);}
    cancelPending();
    return r==ERROR_SUCCESS || r==ERROR_FILE_NOT_FOUND;
}
bool readConfig(Config& c) {
    HKEY k{};
    if(RegOpenKeyExW(HKEY_CURRENT_USER,configKey,0,KEY_QUERY_VALUE,&k)!=ERROR_SUCCESS) return false;
    DWORD size=sizeof(c),type{};
    LONG r=RegQueryValueExW(k,L"ConfigV3",nullptr,&type,reinterpret_cast<BYTE*>(&c),&size);
    RegCloseKey(k);
    return r==ERROR_SUCCESS && type==REG_BINARY && size==sizeof(c) && c.version==3 &&
        c.monitor[0] && c.monitor[255]==0 && valid(c.startup) && valid(c.target) &&
        c.delayMinutes>=1 && c.delayMinutes<=maxDelay;
}
DWORD legacyHz(const wchar_t* name) {
    HKEY k{}; DWORD value{},size=sizeof(value),type{};
    if(RegOpenKeyExW(HKEY_CURRENT_USER,configKey,0,KEY_QUERY_VALUE,&k)!=ERROR_SUCCESS) return 0;
    const LONG r=RegQueryValueExW(k,name,nullptr,&type,reinterpret_cast<BYTE*>(&value),&size);
    RegCloseKey(k);return r==ERROR_SUCCESS && type==REG_DWORD && size==sizeof(value) ? value : 0;
}
bool saveConfig(const Config& c) {
    HKEY k{};
    if(RegCreateKeyExW(HKEY_CURRENT_USER,configKey,0,nullptr,0,KEY_SET_VALUE,nullptr,&k,nullptr)!=ERROR_SUCCESS) return false;
    LONG r=RegSetValueExW(k,L"ConfigV3",0,REG_BINARY,reinterpret_cast<const BYTE*>(&c),sizeof(c));
    RegCloseKey(k);return r==ERROR_SUCCESS;
}
bool installStartup() {
    wchar_t local[32768]{}, exe[32768]{};
    DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);
    if(!n || n>=32768) return false;
    n=GetModuleFileNameW(nullptr,exe,32768);
    if(!n || n>=32768) return false;
    const std::wstring dir=std::wstring(local)+L"\\AutoRefreshRate";
    if(!CreateDirectoryW(dir.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS) return false;
    const std::wstring dst=dir+L"\\AutoRefreshRate-v3.exe";
    if(_wcsicmp(exe,dst.c_str())!=0) {
        bool copied=false;
        for(int i=0;i<60;++i) {
            if(CopyFileW(exe,dst.c_str(),FALSE)){copied=true;break;}
            const DWORD e=GetLastError();
            if(e!=ERROR_SHARING_VIOLATION && e!=ERROR_ACCESS_DENIED && e!=ERROR_LOCK_VIOLATION) break;
            Sleep(100);
        }
        if(!copied) return false;
    }
    const std::wstring command=L"\""+dst+L"\" --auto";
    if(command.size()>259) return false; // Run key command-line limit.
    HKEY k{};
    if(RegCreateKeyExW(HKEY_CURRENT_USER,runKey,0,nullptr,0,KEY_SET_VALUE,nullptr,&k,nullptr)!=ERROR_SUCCESS) return false;
    LONG r=RegSetValueExW(k,runValue,0,REG_SZ,reinterpret_cast<const BYTE*>(command.c_str()),
        static_cast<DWORD>((command.size()+1)*sizeof(wchar_t)));
    RegCloseKey(k);return r==ERROR_SUCCESS;
}
void worker(bool manual) {
    HANDLE lock{};
    for(int i=0;i<(manual?70:1);++i) {
        lock=CreateMutexW(nullptr,FALSE,mutexName);
        if(!lock || GetLastError()!=ERROR_ALREADY_EXISTS) break;
        CloseHandle(lock);lock=nullptr;Sleep(100);
    }
    if(!lock) {if(manual) message(L"Another timer is running. Disable startup and try again.");return;}
    HANDLE event=CreateEventW(nullptr,TRUE,FALSE,eventName);
    if(!event || !enabled()) {if(event)CloseHandle(event);CloseHandle(lock);return;}
    Config c{};Display d;Mode previous{};
    if(!readConfig(c) || !findDisplay(c.monitor,d) || !currentMode(d,previous) ||
       !testMode(d,c.startup) || !testMode(d,c.target)) {
        message(L"The configured monitor or display mode is no longer available. No display settings were changed.");
    } else if(WaitForSingleObject(event,0)==WAIT_TIMEOUT && enabled()) {
        if(!applyMode(d,c.startup,CDS_UPDATEREGISTRY)) {
            const bool restored=applyMode(d,previous,CDS_UPDATEREGISTRY);
            message(restored ? L"The startup mode failed. The previous mode was restored." :
                               L"The startup mode failed and could not be restored. Check Windows display settings.");
        } else if(WaitForSingleObject(event,c.delayMinutes*60000u)==WAIT_TIMEOUT && enabled()) {
            // Resolve the identity again: display names can change after unplugging.
            Display updated;
            if(!findDisplay(c.monitor,updated)) message(L"The selected monitor was disconnected. The delayed switch was skipped.");
            else {
                Mode beforeTarget{};
                if(!currentMode(updated,beforeTarget)) message(L"The current mode could not be read. The delayed switch was skipped.");
                else if(!applyMode(updated,c.target,0)) {
                    const bool restored=applyMode(updated,beforeTarget,0);
                    message(restored ? L"The delayed mode failed. The previous mode was restored." :
                                       L"The delayed mode failed and could not be restored. Check Windows display settings.");
                }
            }
        }
    }
    CloseHandle(event);CloseHandle(lock);
}

// Compact native square-cornered controls.
enum : int { ID_MONITOR=100,ID_START_RES,ID_START_HZ,ID_TARGET_RES,ID_TARGET_HZ,ID_DELAY,
    ID_SAVE=200,ID_DISABLE,ID_TEST_START,ID_TEST_TARGET,ID_KEEP,ID_REVERT,ID_CLOSE,ID_REFRESH };
int scale(int n){return MulDiv(n,dpi,96);}
HWND control(const wchar_t* kind,const wchar_t* label,DWORD style,int x,int y,int w,int h,int id=0,DWORD ex=0) {
    HWND c=CreateWindowExW(ex,kind,label,WS_CHILD|WS_VISIBLE|style,scale(x),scale(y),scale(w),scale(h),
        window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),instance,nullptr);
    SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
    return c;
}
HWND combo(int x,int y,int w,int id) {
    return control(L"COMBOBOX",L"",WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST,x,y,w,220,id);
}
int selected(HWND c) {return static_cast<int>(SendMessageW(c,CB_GETCURSEL,0,0));}
void select(HWND c,int i){SendMessageW(c,CB_SETCURSEL,static_cast<WPARAM>(i),0);}
void add(HWND c,const std::wstring& s){SendMessageW(c,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s.c_str()));}
void clear(HWND c){SendMessageW(c,CB_RESETCONTENT,0,0);}
const Display* selectedDisplay() {
    int i=selected(monitorBox);return i>=0 && static_cast<size_t>(i)<displays.size()?&displays[i]:nullptr;
}
Mode selectedMode(HWND rate,const std::vector<Mode>& list) {
    int i=selected(rate);return i>=0 && static_cast<size_t>(i)<list.size()?list[i]:Mode{};
}
void refreshRates(HWND res,HWND rate,std::vector<Mode>& list,const Mode& preferred) {
    list.clear();clear(rate);
    int i=selected(res);if(i<0 || static_cast<size_t>(i)>=resolutions.size()) return;
    auto r=resolutions[i];int choice=-1,sameHz=-1;
    for(const auto& m:modes) if(m.width==r.w && m.height==r.h) {
        if(m==preferred) choice=static_cast<int>(list.size());
        if(m.hz==preferred.hz && sameHz<0) sameHz=static_cast<int>(list.size());
        list.push_back(m);
        add(rate,num(m.hz)+L" Hz"+((m.flags&DM_INTERLACED)?L" (i)":L""));
    }
    if(!list.empty())select(rate,choice>=0?choice:sameHz>=0?sameHz:0);
}
void fillResolution(HWND res,const Mode& wanted) {
    clear(res);int choice=-1;
    for(size_t i=0;i<resolutions.size();++i) {
        auto r=resolutions[i];add(res,resolutionText(r.w,r.h));
        if(r.w==wanted.width&&r.h==wanted.height)choice=static_cast<int>(i);
    }
    if(!resolutions.empty())select(res,choice>=0?choice:0);
}
void syncButtons(){
    const bool available=!preview && !modes.empty() && selectedDisplay()!=nullptr;
    EnableWindow(saveButton,available);EnableWindow(testStart,available);EnableWindow(testTarget,available);
    for(auto c:settingsControls)EnableWindow(c,!preview);
    ShowWindow(keepButton,preview?SW_SHOW:SW_HIDE);
    ShowWindow(revertButton,preview?SW_SHOW:SW_HIDE);
}
void updateStatus() {
    SetWindowTextW(statusLabel,modes.empty()?L"No compatible display modes found.":
        enabled()?L"Automatic startup: enabled":L"Automatic startup: disabled");
    syncButtons();
}
void loadModes(Mode a={},Mode b={}) {
    modes.clear();resolutions.clear();Mode curr{};
    const Display* d=selectedDisplay();
    if(d){currentMode(*d,curr);modes=enumerateModes(*d);}
    if(!valid(a))a=curr;if(!valid(b))b=curr;
    for(const auto& m:modes) if(resolutions.empty() || resolutions.back().w!=m.width || resolutions.back().h!=m.height)
        resolutions.push_back({m.width,m.height});
    fillResolution(startRes,a);fillResolution(targetRes,b);
    refreshRates(startRes,startHz,startRates,a);refreshRates(targetRes,targetHz,targetRates,b);
    SetWindowTextW(currentLabel,valid(curr)?(L"Current: "+modeText(curr)).c_str():L"Current: unavailable");
    updateStatus();
}
void refreshDisplays(bool preserve) {
    std::wstring identity;
    Mode a{},b{};
    if(preserve) {
        if(const Display* d=selectedDisplay()) identity=d->identity;
        a=selectedMode(startHz,startRates);b=selectedMode(targetHz,targetRates);
    } else if(hasConfig){identity=configured.monitor;a=configured.startup;b=configured.target;}
    displays=enumerateDisplays();clear(monitorBox);
    int pick=-1,primary=-1;
    for(size_t i=0;i<displays.size();++i){
        add(monitorBox,displays[i].label);
        if(displays[i].identity==identity)pick=static_cast<int>(i);
        if(displays[i].primary)primary=static_cast<int>(i);
    }
    const bool matched=pick>=0;
    if(!matched){pick=primary>=0?primary:displays.empty()?-1:0;a={};b={};}
    select(monitorBox,pick);
    if(!preserve&&!hasConfig && pick>=0){
        Mode curr{};if(currentMode(displays[pick],curr)){a=b=curr;
            DWORD s=legacyHz(L"StartupHz"),t=legacyHz(L"TargetHz");if(s>1)a.hz=s;if(t>1)b.hz=t;}
    }
    loadModes(a,b);
    if(!identity.empty()&&!matched)SetWindowTextW(statusLabel,L"Previous monitor is unavailable. Select a monitor before saving.");
}
void previewStatus() {
    const ULONGLONG now=GetTickCount64();
    const DWORD left=now>=previewUntil?0:static_cast<DWORD>((previewUntil-now+999)/1000);
    SetWindowTextW(statusLabel,(L"Keep this display mode? Reverting in "+num(left)+L"s.").c_str());
}
void finishPreview(bool keep) {
    if(!preview)return;
    KillTimer(window,previewTimer);
    preview=false;
    Display d;
    const bool found=findDisplay(previewDisplay.identity,d);
    bool ok=false;
    if(found) {
        if(keep){ok=applyMode(d,previewRequested,CDS_UPDATEREGISTRY);
            if(!ok)applyMode(d,previewOriginal,CDS_UPDATEREGISTRY);}
        else ok=applyMode(d,previewOriginal,0);
    }
    refreshDisplays(true);
    if(!ok)message(L"Unable to verify the requested display mode. Check Windows display settings.");
}
void beginPreview(Mode m) {
    if(preview||!valid(m))return;
    const Display* d=selectedDisplay();if(!d)return;
    Display resolved;
    if(!findDisplay(d->identity,resolved)||!currentMode(resolved,previewOriginal)||!testMode(resolved,m)){
        message(L"Windows did not accept this display mode.");return;
    }
    previewDisplay=resolved;previewRequested=m;previewUntil=GetTickCount64()+15000;
    preview=true;syncButtons();previewStatus();
    if(!SetTimer(window,previewTimer,250,nullptr)) {preview=false;updateStatus();message(L"Could not start the recovery timer. No mode was applied.");return;}
    cancelPending();
    if(!applyMode(resolved,m,0)){
        finishPreview(false);message(L"The tested display mode could not be applied.");return;
    }
}
bool readForm(Config& c) {
    const Display* d=selectedDisplay(); if(!d)return false;
    c=Config{};if(d->identity.size()>=256)return false;
    wcsncpy_s(c.monitor,256,d->identity.c_str(),_TRUNCATE);
    c.startup=selectedMode(startHz,startRates);c.target=selectedMode(targetHz,targetRates);
    wchar_t delay[16]{};GetWindowTextW(delayEdit,delay,16);
    wchar_t* end{};const unsigned long value=wcstoul(delay,&end,10);
    if(end==delay||*end||value<1||value>maxDelay)return false;
    c.delayMinutes=static_cast<DWORD>(value);
    Display resolved;
    return valid(c.startup)&&valid(c.target)&&findDisplay(c.monitor,resolved)&&
        testMode(resolved,c.startup)&&testMode(resolved,c.target);
}
LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    switch(msg){
    case WM_CREATE:
        window=w;
        control(L"STATIC",L"Monitor",0,12,13,66,20);
        monitorBox=combo(82,10,358,ID_MONITOR);
        currentLabel=control(L"STATIC",L"",0,12,40,428,20);
        control(L"STATIC",L"Display mode",0,12,69,115,20);
        control(L"STATIC",L"Resolution",0,130,69,140,20);
        control(L"STATIC",L"Refresh rate",0,275,69,120,20);
        control(L"STATIC",L"At sign-in",0,12,96,115,20);
        startRes=combo(130,92,140,ID_START_RES);startHz=combo(275,92,165,ID_START_HZ);
        control(L"STATIC",L"After delay",0,12,126,115,20);
        targetRes=combo(130,122,140,ID_TARGET_RES);targetHz=combo(275,122,165,ID_TARGET_HZ);
        control(L"STATIC",L"Delay (minutes)",0,12,157,115,20);
        delayEdit=control(L"EDIT",num(hasConfig?configured.delayMinutes:5).c_str(),ES_NUMBER|WS_TABSTOP|ES_AUTOHSCROLL,130,153,74,24,ID_DELAY,WS_EX_CLIENTEDGE);
        SendMessageW(delayEdit,EM_SETLIMITTEXT,4,0);
        control(L"BUTTON",L"Refresh list",WS_TABSTOP,330,153,110,24,ID_REFRESH);
        testStart=control(L"BUTTON",L"Test startup",WS_TABSTOP,12,190,104,26,ID_TEST_START);
        testTarget=control(L"BUTTON",L"Test delayed",WS_TABSTOP,122,190,104,26,ID_TEST_TARGET);
        keepButton=control(L"BUTTON",L"Keep",WS_TABSTOP,275,190,76,26,ID_KEEP);
        revertButton=control(L"BUTTON",L"Revert",WS_TABSTOP,358,190,82,26,ID_REVERT);
        statusLabel=control(L"STATIC",L"",0,12,229,428,36);
        saveButton=control(L"BUTTON",L"Save && start timer",WS_TABSTOP|BS_DEFPUSHBUTTON,12,267,153,29,ID_SAVE);
        disableButton=control(L"BUTTON",L"Disable startup",WS_TABSTOP,172,267,126,29,ID_DISABLE);
        control(L"BUTTON",L"Close",WS_TABSTOP,362,267,78,29,ID_CLOSE);
        settingsControls={monitorBox,startRes,startHz,targetRes,targetHz,delayEdit,disableButton,GetDlgItem(w,ID_REFRESH)};
        refreshDisplays(false);return 0;
    case WM_COMMAND:
        if(preview && LOWORD(wp)!=ID_KEEP && LOWORD(wp)!=ID_REVERT && LOWORD(wp)!=ID_CLOSE)return 0;
        switch(LOWORD(wp)){
        case ID_MONITOR:if(HIWORD(wp)==CBN_SELCHANGE)loadModes();return 0;
        case ID_START_RES:if(HIWORD(wp)==CBN_SELCHANGE)refreshRates(startRes,startHz,startRates,selectedMode(startHz,startRates));return 0;
        case ID_TARGET_RES:if(HIWORD(wp)==CBN_SELCHANGE)refreshRates(targetRes,targetHz,targetRates,selectedMode(targetHz,targetRates));return 0;
        case ID_REFRESH:refreshDisplays(true);return 0;
        case ID_TEST_START:beginPreview(selectedMode(startHz,startRates));return 0;
        case ID_TEST_TARGET:beginPreview(selectedMode(targetHz,targetRates));return 0;
        case ID_KEEP:finishPreview(true);return 0;
        case ID_REVERT:finishPreview(false);return 0;
        case ID_DISABLE:if(!disable())message(L"Could not disable automatic startup.");updateStatus();return 0;
        case ID_SAVE:
            if(!readForm(pending)){message(L"Choose supported modes and a delay of 1-1440 minutes.");return 0;}
            cancelPending();
            if(!saveConfig(pending)||!installStartup()){
                message(L"Could not save configuration or register automatic startup.");return 0;
            }
            runAfter=true;DestroyWindow(w);return 0;
        case ID_CLOSE:SendMessageW(w,WM_CLOSE,0,0);return 0;
        }break;
    case WM_DISPLAYCHANGE:case WM_DEVICECHANGE:
        if(!preview)SetTimer(w,refreshTimer,500,nullptr);return 0;
    case WM_TIMER:
        if(wp==previewTimer && preview){if(GetTickCount64()>=previewUntil)finishPreview(false);else previewStatus();return 0;}
        if(wp==refreshTimer){KillTimer(w,refreshTimer);if(!preview)refreshDisplays(true);return 0;}
        break;
    case WM_CLOSE:if(preview)finishPreview(false);DestroyWindow(w);return 0;
    case WM_DESTROY:KillTimer(w,previewTimer);KillTimer(w,refreshTimer);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}
} // namespace
int WINAPI wWinMain(HINSTANCE h,HINSTANCE,LPWSTR,int show) {
    int argc=0;LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    bool automatic=argv && argc==2 && _wcsicmp(argv[1],L"--auto")==0;
    if(argv)LocalFree(argv);
    if(automatic){worker(false);return 0;}
    hasConfig=readConfig(configured);
    instance=h;SetProcessDPIAware();
    HDC dc=GetDC(nullptr);if(dc){dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(nullptr,dc);}if(dpi<=0)dpi=96;
    WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.hInstance=h;wc.lpfnWndProc=proc;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_BTNFACE+1);
    wc.lpszClassName=L"AutoRefreshRateV3";
    if(!RegisterClassExW(&wc)){message(L"Could not create the settings window.");return 1;}
    DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    RECT rect{0,0,scale(452),scale(308)};AdjustWindowRectEx(&rect,style,FALSE,0);
    HWND w=CreateWindowExW(0,wc.lpszClassName,title,style,CW_USEDEFAULT,CW_USEDEFAULT,
        rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,h,nullptr);
    if(!w){message(L"Could not open the settings window.");return 1;}
    ShowWindow(w,show);UpdateWindow(w);
    MSG m{};BOOL result{};
    while((result=GetMessageW(&m,nullptr,0,0))>0){if(!IsDialogMessageW(w,&m)){TranslateMessage(&m);DispatchMessageW(&m);}}
    window=nullptr;
    if(runAfter && result==0)worker(true);
    return result<0?1:0;
}

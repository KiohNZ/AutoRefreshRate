typedef unsigned int DWORD; typedef int LONG; typedef unsigned short WORD; typedef int BOOL; typedef unsigned char BYTE; typedef unsigned short WCHAR; typedef void* HANDLE; typedef void* HKEY;
#define API __declspec(dllimport)
#define W(s) ((const WCHAR*)L##s)
#define NULL ((void*)0)
#define HKCU ((HKEY)(long long)(int)0x80000001)
#define MAXPATH 260
#define MB_ICONERROR 0x10
#define MB_ICONINFORMATION 0x40
#define MB_YESNOCANCEL 3
#define MB_YESNO 4
#define MB_DEFBUTTON2 0x100
#define IDYES 6
#define IDNO 7
#define ERROR_ALREADY_EXISTS 183
#define WAIT_TIMEOUT 258
#define DM_DISPLAYFREQUENCY 0x400000
#define CDS_UPDATEREGISTRY 1
#define CDS_TEST 2
#define ENUM_CURRENT_SETTINGS ((DWORD)-1)
typedef struct { WCHAR dmDeviceName[32]; WORD dmSpecVersion,dmDriverVersion,dmSize,dmDriverExtra; DWORD dmFields; LONG dmPositionX,dmPositionY; DWORD dmDisplayOrientation,dmDisplayFixedOutput; short dmColor,dmDuplex,dmYResolution,dmTTOption,dmCollate; WCHAR dmFormName[32]; WORD dmLogPixels; DWORD dmBitsPerPel,dmPelsWidth,dmPelsHeight,dmDisplayFlags,dmDisplayFrequency,dmICMMethod,dmICMIntent,dmMediaType,dmDitherType,dmReserved1,dmReserved2,dmPanningWidth,dmPanningHeight; } DEVMODEW;
_Static_assert(sizeof(DEVMODEW)==220,"DEVMODE size");
_Static_assert(__builtin_offsetof(DEVMODEW,dmDisplayFrequency)==184,"frequency offset");
API BOOL EnumDisplaySettingsW(const WCHAR*,DWORD,DEVMODEW*);
API LONG ChangeDisplaySettingsW(DEVMODEW*,DWORD);
API int MessageBoxW(void*,const WCHAR*,const WCHAR*,unsigned int);
API DWORD GetEnvironmentVariableW(const WCHAR*,WCHAR*,DWORD);
API DWORD GetModuleFileNameW(void*,WCHAR*,DWORD);
API BOOL CreateDirectoryW(const WCHAR*,void*);
API BOOL CopyFileW(const WCHAR*,const WCHAR*,BOOL);
API int lstrcmpiW(const WCHAR*,const WCHAR*);
API DWORD GetLastError(void);
API HANDLE CreateMutexW(void*,BOOL,const WCHAR*);
API HANDLE CreateEventW(void*,BOOL,BOOL,const WCHAR*);
API HANDLE OpenEventW(DWORD,BOOL,const WCHAR*);
API BOOL SetEvent(HANDLE);
API DWORD WaitForSingleObject(HANDLE,DWORD);
API BOOL CloseHandle(HANDLE);
API WCHAR* GetCommandLineW(void);
API void ExitProcess(unsigned int);
API void Sleep(DWORD);
API LONG RegCreateKeyExW(HKEY,const WCHAR*,DWORD,WCHAR*,DWORD,DWORD,void*,HKEY*,DWORD*);
API LONG RegOpenKeyExW(HKEY,const WCHAR*,DWORD,DWORD,HKEY*);
API LONG RegSetValueExW(HKEY,const WCHAR*,DWORD,DWORD,const BYTE*,DWORD);
API LONG RegQueryValueExW(HKEY,const WCHAR*,DWORD*,DWORD*,BYTE*,DWORD*);
API LONG RegDeleteValueW(HKEY,const WCHAR*);
API LONG RegCloseKey(HKEY);
static const WCHAR* title=W("Auto Refresh Rate v2.0");
static const WCHAR* runkey=W("Software\\Microsoft\\Windows\\CurrentVersion\\Run");
static const WCHAR* runvalue=W("AutoRefreshRate120to144");
static const WCHAR* mutexname=W("Local\\AutoRefreshRate120to144.Mutex");
static const WCHAR* eventname=W("Local\\AutoRefreshRate120to144.Stop");
static unsigned len(const WCHAR* s){unsigned n=0;while(s[n])n++;return n;}
static void append(WCHAR* d,const WCHAR* s){unsigned n=len(d);while((* (d+n++)=*s++));}
static void zero(void* p,unsigned n){volatile BYTE* b=p;while(n--)*b++=0;}
static void msg(const WCHAR* s,unsigned flags){MessageBoxW(NULL,s,title,flags);}
static int auto_arg(void){WCHAR* p=GetCommandLineW();if(*p=='"'){p++;while(*p&&*p!='"')p++;if(*p)p++;}else while(*p&&*p!=' '&&*p!='\t')p++;while(*p==' '||*p=='\t')p++;return lstrcmpiW(p,W("--auto"))==0;}
static int enabled(void){HKEY k;DWORD t=0,n=0; if(RegOpenKeyExW(HKCU,runkey,0,1,&k))return 0;LONG r=RegQueryValueExW(k,runvalue,NULL,&t,NULL,&n);RegCloseKey(k);return r==0;}
static int install(void){WCHAR dst[MAXPATH],src[MAXPATH],cmd[MAXPATH+16];DWORD n=GetEnvironmentVariableW(W("LOCALAPPDATA"),dst,MAXPATH);if(!n||n>=MAXPATH-50)return 0;append(dst,W("\\AutoRefreshRate"));if(!CreateDirectoryW(dst,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return 0;append(dst,W("\\AutoRefreshRate-v2.exe"));n=GetModuleFileNameW(NULL,src,MAXPATH);if(!n||n>=MAXPATH)return 0;if(lstrcmpiW(src,dst)){int copied=0;for(int i=0;i<60;i++){if(CopyFileW(src,dst,0)){copied=1;break;}DWORD e=GetLastError();if(e!=5&&e!=32&&e!=33)break;Sleep(100);}if(!copied)return 0;}cmd[0]=0;append(cmd,W("\""));append(cmd,dst);append(cmd,W("\" --auto"));if(len(cmd)>260)return 0;HKEY k;if(RegCreateKeyExW(HKCU,runkey,0,NULL,0,2,NULL,&k,NULL))return 0;LONG r=RegSetValueExW(k,runvalue,0,1,(const BYTE*)cmd,(len(cmd)+1)*2);RegCloseKey(k);return r==0;}
static int disable(void){HKEY k;LONG r=RegOpenKeyExW(HKCU,runkey,0,2,&k);if(r!=0&&r!=2)return 0;if(!r){r=RegDeleteValueW(k,runvalue);RegCloseKey(k);if(r&&r!=2)return 0;}HANDLE e=OpenEventW(2,0,eventname);if(e){SetEvent(e);CloseHandle(e);}return 1;}
static BOOL getmode(DWORD i,DEVMODEW* m){zero(m,sizeof(*m));m->dmSize=sizeof(*m);return EnumDisplaySettingsW(NULL,i,m);}
static int setrate(DWORD hz,DWORD flags){DEVMODEW current,m;if(!getmode(ENUM_CURRENT_SETTINGS,&current))return 0;for(DWORD i=0;i<4096;i++){if(!getmode(i,&m))break;if(m.dmPelsWidth!=current.dmPelsWidth||m.dmPelsHeight!=current.dmPelsHeight||m.dmBitsPerPel!=current.dmBitsPerPel||m.dmDisplayOrientation!=current.dmDisplayOrientation||m.dmDisplayFlags!=current.dmDisplayFlags||m.dmDisplayFrequency!=hz)continue;m.dmFields=DM_DISPLAYFREQUENCY;if(ChangeDisplaySettingsW(&m,CDS_TEST)!=0)continue;if(ChangeDisplaySettingsW(&m,flags)!=0)continue;if(getmode(ENUM_CURRENT_SETTINGS,&current)&&current.dmDisplayFrequency==hz)return 1;return 0;}return 0;}

/* Native Windows UI and settings. No runtime dependencies beyond Windows. */
typedef void* HWND; typedef void* HINSTANCE; typedef void* HBRUSH; typedef void* HFONT; typedef void* HCURSOR; typedef void* HICON; typedef unsigned long long WPARAM; typedef long long LPARAM; typedef long long LRESULT; typedef unsigned int UINT;
typedef struct { LONG x,y; } POINT;
typedef struct { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; DWORD lPrivate; } MSG;
typedef struct { UINT cbSize,style; LRESULT (*lpfnWndProc)(HWND,UINT,WPARAM,LPARAM); int cbClsExtra,cbWndExtra; HINSTANCE hInstance; HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground; const WCHAR *lpszMenuName,*lpszClassName; HICON hIconSm; } WNDCLASSEXW;
API HINSTANCE GetModuleHandleW(const WCHAR*);
API void Sleep(DWORD);
API BOOL SetProcessDPIAware(void);
API unsigned short RegisterClassExW(const WNDCLASSEXW*);
API HWND CreateWindowExW(DWORD,const WCHAR*,const WCHAR*,DWORD,int,int,int,int,HWND,void*,HINSTANCE,void*);
API BOOL ShowWindow(HWND,int);
API BOOL UpdateWindow(HWND);
API BOOL DestroyWindow(HWND);
API LRESULT DefWindowProcW(HWND,UINT,WPARAM,LPARAM);
API int GetMessageW(MSG*,HWND,UINT,UINT);
API BOOL TranslateMessage(const MSG*);
API LRESULT DispatchMessageW(const MSG*);
API void PostQuitMessage(int);
API LRESULT SendMessageW(HWND,UINT,WPARAM,LPARAM);
API BOOL SetWindowTextW(HWND,const WCHAR*);
API BOOL EnableWindow(HWND,BOOL);
API HCURSOR LoadCursorW(HINSTANCE,const WCHAR*);
API void* GetStockObject(int);
API BOOL IsDialogMessageW(HWND,MSG*);
static const WCHAR* configkey=W("Software\\AutoRefreshRate");
static DWORD start_hz=120,target_hz=144;
static int read_settings(void){HKEY k;if(RegOpenKeyExW(HKCU,configkey,0,1,&k))return 0;DWORD a=0,b=0,t=0,n=4;LONG r=RegQueryValueExW(k,W("StartupHz"),NULL,&t,(BYTE*)&a,&n);int ok=!r&&t==4&&n==4&&a>1;n=4;t=0;r=RegQueryValueExW(k,W("TargetHz"),NULL,&t,(BYTE*)&b,&n);ok=ok&&!r&&t==4&&n==4&&b>1;RegCloseKey(k);if(ok){start_hz=a;target_hz=b;}return ok;}
static int save_settings(DWORD a,DWORD b){HKEY k;if(RegCreateKeyExW(HKCU,configkey,0,NULL,0,2,NULL,&k,NULL))return 0;LONG r=RegSetValueExW(k,W("StartupHz"),0,4,(BYTE*)&a,4);LONG q=RegSetValueExW(k,W("TargetHz"),0,4,(BYTE*)&b,4);RegCloseKey(k);return !r&&!q;}
static void cancel_pending(void){HANDLE e=OpenEventW(2,0,eventname);if(e){SetEvent(e);CloseHandle(e);}}
static void worker(int manual){HANDLE mutex=0;for(int i=0;i<60;i++){mutex=CreateMutexW(NULL,0,mutexname);if(!mutex)break;if(GetLastError()!=ERROR_ALREADY_EXISTS)break;CloseHandle(mutex);mutex=0;if(!manual)break;Sleep(100);}if(!mutex){if(manual)msg(W("Another timer is running or could not be stopped. Reopen the tool to try again."),MB_ICONERROR);return;}
HANDLE event=CreateEventW(NULL,1,0,eventname);if(!event){CloseHandle(mutex);return;}if(!enabled()){CloseHandle(event);CloseHandle(mutex);return;}
read_settings();if(!setrate(start_hz,CDS_UPDATEREGISTRY)){msg(W("The selected startup refresh rate could not be applied. No delayed switch was attempted. Check Windows Advanced display settings."),MB_ICONERROR);goto done;}
if(WaitForSingleObject(event,300000)==WAIT_TIMEOUT&&enabled()){if(!setrate(target_hz,0)){setrate(start_hz,CDS_UPDATEREGISTRY);msg(W("The selected target refresh rate was not accepted. The tool attempted to restore your startup refresh rate."),MB_ICONERROR);}}
done:CloseHandle(event);CloseHandle(mutex);}
static HWND combo_start,combo_target,status,save_button;static HINSTANCE inst;static int run_after=0;static DWORD rates[512];static unsigned count=0;static DEVMODEW active_mode;
static void collect_rates(void){DEVMODEW m;if(!getmode(ENUM_CURRENT_SETTINGS,&active_mode))return;for(DWORD i=0;i<4096;i++){if(!getmode(i,&m))break;if(m.dmPelsWidth!=active_mode.dmPelsWidth||m.dmPelsHeight!=active_mode.dmPelsHeight||m.dmBitsPerPel!=active_mode.dmBitsPerPel||m.dmDisplayOrientation!=active_mode.dmDisplayOrientation||m.dmDisplayFlags!=active_mode.dmDisplayFlags||m.dmDisplayFrequency<=1)continue;DWORD hz=m.dmDisplayFrequency;m.dmFields=DM_DISPLAYFREQUENCY;if(ChangeDisplaySettingsW(&m,CDS_TEST)!=0)continue;unsigned j=0;while(j<count&&rates[j]<hz)j++;if(j<count&&rates[j]==hz)continue;if(count==512)continue;for(unsigned k=count;k>j;k--)rates[k]=rates[k-1];rates[j]=hz;count++;}}
static void number(WCHAR* s,DWORD a){WCHAR tmp[12];unsigned n=0;do{tmp[n++]=(WCHAR)('0'+a%10);a/=10;}while(a);unsigned j=0;while(n)s[j++]=tmp[--n];s[j]=0;}
static HWND control(HWND parent,const WCHAR* cls,const WCHAR* name,DWORD style,int x,int y,int w,int h,int id){HWND c=CreateWindowExW(0,cls,name,0x50000000|style,x,y,w,h,parent,(void*)(long long)id,inst,NULL);if(c)SendMessageW(c,0x30,(WPARAM)GetStockObject(17),1);return c;}
static int index_of(DWORD v){for(unsigned i=0;i<count;i++)if(rates[i]==v)return (int)i;return -1;}
static void fill_combo(HWND c,DWORD wanted){for(unsigned i=0;i<count;i++){WCHAR text[24];number(text,rates[i]);append(text,W(" Hz"));LRESULT p=SendMessageW(c,0x143,0,(LPARAM)text);if(p>=0)SendMessageW(c,0x151,(WPARAM)p,rates[i]);}int idx=index_of(wanted);if(idx<0)idx=index_of(active_mode.dmDisplayFrequency);if(idx<0&&count)idx=0;if(idx>=0)SendMessageW(c,0x14e,idx,0);}
static DWORD selection(HWND c){LRESULT i=SendMessageW(c,0x147,0,0);if(i<0)return 0;LRESULT v=SendMessageW(c,0x150,(WPARAM)i,0);return v>1?(DWORD)v:0;}
static void refresh_status(void){SetWindowTextW(status,enabled()?W("Automatic startup: enabled"):W("Automatic startup: disabled"));}
static LRESULT window_proc(HWND w,UINT m,WPARAM wp,LPARAM lp){switch(m){case 1:{WCHAR info[100];control(w,W("STATIC"),W("Choose your refresh rates"),0,20,16,390,22,0);info[0]=0;append(info,W("Primary display: "));WCHAR n[16];number(n,active_mode.dmPelsWidth);append(info,n);append(info,W(" x "));number(n,active_mode.dmPelsHeight);append(info,n);append(info,W("   |   Current: "));number(n,active_mode.dmDisplayFrequency);append(info,n);append(info,W(" Hz"));control(w,W("STATIC"),info,0,20,42,400,22,0);control(w,W("STATIC"),W("At Windows sign-in"),0,20,81,185,22,0);combo_start=control(w,W("COMBOBOX"),W(""),0x100003|0x00200000,215,76,177,220,101);control(w,W("STATIC"),W("After 5 minutes"),0,20,119,185,22,0);combo_target=control(w,W("COMBOBOX"),W(""),0x100003|0x00200000,215,114,177,220,102);fill_combo(combo_start,start_hz);fill_combo(combo_target,target_hz);control(w,W("STATIC"),W("Only rates supported at your current resolution are shown.\nThe screen may briefly go black when switching."),0,20,160,395,43,0);status=control(w,W("STATIC"),W(""),0,20,208,390,22,0);refresh_status();save_button=control(w,W("BUTTON"),W("Save & start timer"),0x100001,20,244,155,34,201);control(w,W("BUTTON"),W("Disable startup"),0x100000,183,244,125,34,202);control(w,W("BUTTON"),W("Close"),0x100000,316,244,76,34,203);if(!count){SetWindowTextW(status,W("No compatible display rates could be detected."));EnableWindow(save_button,0);}return 0;}
case 0x111:{switch((unsigned)wp&0xffff){case 201:{DWORD a=selection(combo_start),b=selection(combo_target);if(!a||!b){msg(W("Select two supported refresh rates."),MB_ICONERROR);return 0;}cancel_pending();if(!save_settings(a,b)||!install()){msg(W("Could not save settings or register startup. Check your Windows account permissions."),MB_ICONERROR);return 0;}start_hz=a;target_hz=b;run_after=1;DestroyWindow(w);return 0;}case 202:if(disable()){refresh_status();msg(W("Automatic startup disabled. Any pending timer has been cancelled. Your current refresh rate is unchanged."),MB_ICONINFORMATION);}else msg(W("Unable to disable automatic startup."),MB_ICONERROR);return 0;case 203:DestroyWindow(w);return 0;}break;}
case 2:PostQuitMessage(0);return 0;}return DefWindowProcW(w,m,wp,lp);}
void entry(void){if(auto_arg()){worker(0);ExitProcess(0);}read_settings();collect_rates();inst=GetModuleHandleW(NULL);SetProcessDPIAware();WNDCLASSEXW wc;zero(&wc,sizeof(wc));wc.cbSize=sizeof(wc);wc.lpfnWndProc=window_proc;wc.hInstance=inst;wc.hCursor=LoadCursorW(NULL,(const WCHAR*)32512);wc.hbrBackground=(HBRUSH)6;wc.lpszClassName=W("AutoRefreshRateV2Window");if(!RegisterClassExW(&wc)){msg(W("Could not create settings window."),MB_ICONERROR);ExitProcess(1);}HWND w=CreateWindowExW(0,wc.lpszClassName,title,0x00ca0000,(int)0x80000000,(int)0x80000000,430,335,NULL,NULL,inst,NULL);if(!w){msg(W("Could not open settings window."),MB_ICONERROR);ExitProcess(1);}ShowWindow(w,5);UpdateWindow(w);MSG message;while(GetMessageW(&message,NULL,0,0)>0){if(!IsDialogMessageW(w,&message)){TranslateMessage(&message);DispatchMessageW(&message);}}if(run_after)worker(1);ExitProcess(0);}

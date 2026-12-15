// 鼠卫兵 — native Win32, no background service or game injection.
#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwctype>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <cstdio>
#include "updater.h"
#include "audio.h"
#include "ui.h"
#include "popup.h"
#include "help.h"
#include "boss-dialog.h"
#include "slint-bundle.h"

using S = std::wstring;
struct Settings {
    S path, filter=L"onmyoji;YysLauncher";
    int width=1113, height=627, count=2, delay=1200, columns=0, opacity=100;
    bool lockRatio=true, bossEnabled=true, autoUpdates=true, setupComplete=false;
    int bossKey='H', bossMods=MOD_CONTROL|MOD_ALT;
    bool fill=false,restoreLayout=false;
    int profile=0,screen=0;
    int smart=0,alerts=0,snap=0,miniAlpha=100,edge=0;
    S devices[21],aliases[20];
    int theme=0;
    int shortcuts[3]{};
    int destinations[20]{};
    S profileName;
    int wednesdayReminder=0, wednesdayFillDay=0;
};
struct Target {
    HWND hwnd{}; DWORD pid{}; uint64_t born{}; S title, process;
};
struct Saved {
    Target target; LONG_PTR ex{}; BYTE alpha=255; COLORREF color{}; DWORD flags=LWA_ALPHA; bool hasAlpha=false;
};
struct Monitor { HMONITOR handle; RECT work; S name,device; };
struct Cell { int x,y,w,h; };
struct LaunchSpec {S executable,args,directory;bool directClient=false;};
static HWND mainWindow, listWindow, statusWindow;
static HINSTANCE instance;
static HFONT bodyFont, titleFont, sectionFont;
static HBRUSH background, cardBrush;
static std::map<HWND,bool> hover;
static int dpi=96;
static bool detailsOpen=false, sizingFields=false, trayReady=false;
static const UINT TrayMessage=WM_APP+1;
static UINT taskbarCreated;
static NOTIFYICONDATAW tray{};
static bool elevated=false, bossRegistered=false, bossActive=false, bossPanelVisible=false, bossBusy=false;
static HWND bossDialog;
static int bossRegistration=3010, registeredKey=0, registeredMods=0, bossTicks=0;
static std::map<HWND,Target> bossHidden;
static Settings cfg;
#include "prompts.inl"
static S configDir, configPath;
static bool loadingList=false, testMode=false, smokeMode=false;
static bool slintHost=false, slintManager=false, slintPanelVisible=true;
static S slintTestDir;
static void slintEvent(const char* kind,const S& value=L"");
static void slintRows();
static void slintSettings();
static void slintLaunchState();
static void slintShowPanel();
static void slintHidePanel();
static HWND slintFrontendWindow();
static HWND dialogOwner();
static std::vector<Target> targets, manualTargets;
static HWND rowVolumeEditor;
static Target volumeTarget;
static std::map<std::pair<DWORD,uint64_t>,S> rowVolumes;
static std::map<HWND,Saved> saved;
static std::map<HWND,Target> hidden;
static std::map<HWND,Target> hiddenCompanions;
static std::vector<Monitor> monitors;
struct Arrangement { std::vector<Target> rows; std::vector<HMONITOR> routes; HMONITOR monitor{}; int ticks=0, stable=0, width=0, height=0; bool resizing=false; };
static Arrangement arrangement;
static int launchRemaining=0, launchTotal=0;
static bool fillingStartup=false;
static LaunchSpec launchSpec;
struct StartupWindow {DWORD pid;uint64_t born;HWND hwnd=nullptr;int width=0,height=0;ULONGLONG stableSince=0,lastSeen=0;};
static std::vector<StartupWindow> startupWindows;
static ULONGLONG startupDeadline=0;
static bool updateBusy=false;
static updates::Result* pendingUpdate=nullptr;
static std::vector<Target> closingWindows;
static std::set<HWND> confirmedDialogs;
static ULONGLONG closeDeadline=0;
static std::map<int,HWND> controls;
enum {
    Path=100, Browse, Count, Delay, Launch, Filter, Refresh,
    Pick, SelectAll, SelectNone, Width, Height, Resize, Columns, Screen, Arrange,
    Opacity, Alpha, Hide, Show, Help, List, Header, Subtitle,
    LPath, LCount, LDelay, LFilter, LWidth, LHeight, LColumns, LScreen,
    LOpacity, LWindows, Hint, Icon, Details, LockRatio, Background,
    Admin, LBoss, BossEnabled, BossKey, BossSave, BossDisable, AutoFind, CloseAll, About,
    Mute, Volume, LLaunch, PathState, QuickKey, ClientBadge
};
static int px(int n){return MulDiv(n,dpi,96);}
static S text(HWND w){int n=GetWindowTextLengthW(w); S s(n+1,L'\0');GetWindowTextW(w,s.data(),n+1);s.resize(n);return s;}
static S value(int id){return text(controls[id]);}
static void set(int id,const S& s){SetWindowTextW(controls[id],s.c_str());}
static void status(const S& s){SetWindowTextW(statusWindow,s.c_str());if(slintHost)slintEvent("STATUS",s);}
static S lower(S s){for(auto& c:s)c=towlower(c);return s;}
static S folderOf(const S& path){auto p=path.find_last_of(L"\\/");return p==S::npos?L"":path.substr(0,p);}
static bool fileExists(const S& p){DWORD a=GetFileAttributesW(p.c_str());return a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_DIRECTORY);}
static uint64_t hash(const void* p,size_t n){auto b=static_cast<const unsigned char*>(p);uint64_t h=14695981039346656037ULL;for(size_t i=0;i<n;i++){h^=b[i];h*=1099511628211ULL;}return h;}
static bool readBytes(const S& p,std::vector<unsigned char>& out){
    HANDLE f=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    LARGE_INTEGER size{};bool ok=GetFileSizeEx(f,&size)&&size.QuadPart>0&&size.QuadPart<=65536;
    if(ok){out.resize((size_t)size.QuadPart);DWORD got{};ok=ReadFile(f,out.data(),(DWORD)out.size(),&got,nullptr)&&got==out.size();}
    CloseHandle(f);return ok;
}
static bool atomicWrite(const S& p,const void* data,size_t n){
    S temp=p+L".tmp";
    HANDLE f=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    DWORD written{};bool ok=WriteFile(f,data,(DWORD)n,&written,nullptr)&&written==n&&FlushFileBuffers(f);
    CloseHandle(f);
    if(ok)ok=MoveFileExW(temp.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
    if(!ok)DeleteFileW(temp.c_str());return ok;
}
static bool number(const S& s,int lo,int hi,int& out){
    if(s.empty()||s.size()>8)return false;int n=0;
    for(wchar_t c:s){if(c<L'0'||c>L'9')return false;n=n*10+c-L'0';}
    if(n<lo||n>hi)return false;out=n;return true;
}
static S clean(S s){s.erase(std::remove(s.begin(),s.end(),L'\r'),s.end());s.erase(std::remove(s.begin(),s.end(),L'\n'),s.end());return s;}
static std::vector<unsigned char> encode(const Settings& c){
    S s=L"SWB-SETTINGS-1\npath="+clean(c.path)+L"\nfilter="+clean(c.filter)+L"\n";
    s+=L"width="+std::to_wstring(c.width)+L"\nheight="+std::to_wstring(c.height)+L"\ncount="+std::to_wstring(c.count);
    s+=L"\ndelay="+std::to_wstring(c.delay)+L"\ncolumns="+std::to_wstring(c.columns)+L"\nopacity="+std::to_wstring(c.opacity)+L"\n";
    s+=L"lockRatio="+S(c.lockRatio?L"1":L"0")+L"\n";
    s+=L"bossEnabled="+S(c.bossEnabled?L"1":L"0")+L"\nbossKey="+std::to_wstring(c.bossKey)+L"\nbossMods="+std::to_wstring(c.bossMods)+L"\n";
    s+=L"autoUpdates="+S(c.autoUpdates?L"1":L"0")+L"\n";
    s+=L"wednesdayReminder="+std::to_wstring(c.wednesdayReminder)+L"\n";
    s+=L"wednesdayFillDay="+std::to_wstring(c.wednesdayFillDay)+L"\n";
    s+=L"setupComplete="+S(c.setupComplete?L"1":L"0")+L"\n";
    auto option=[&](S key,S val){if(!val.empty())s+=key+L"="+clean(val)+L"\n";};
    if(c.smart)option(L"smart",L"1");
    if(c.alerts)option(L"alerts",L"1");
    if(c.snap)option(L"snap",L"1");
    if(c.edge)option(L"edge",L"1");
    if(c.miniAlpha!=100)option(L"miniAlpha",std::to_wstring(c.miniAlpha));
    for(int i=0;i<21;i++){
        option(L"device"+std::to_wstring(i),c.devices[i]);
        if(i<20)option(L"alias"+std::to_wstring(i),c.aliases[i]);
    }
    if(c.theme)s+=L"theme="+std::to_wstring(c.theme)+L"\n";
    for(int i=0;i<3;i++)if(c.shortcuts[i])s+=L"shortcut"+std::to_wstring(i)+L"="+std::to_wstring(c.shortcuts[i])+L"\n";
    for(int i=0;i<20;i++)if(c.destinations[i])s+=L"display"+std::to_wstring(i)+L"="+std::to_wstring(c.destinations[i])+L"\n";
    if(c.fill)s+=L"fill=1\n";
    if(c.restoreLayout)s+=L"restoreLayout=1\n";
    if(c.screen)s+=L"screen="+std::to_wstring(c.screen)+L"\n";
    if(c.profile)s+=L"profile="+std::to_wstring(c.profile)+L"\nprofileName="+clean(c.profileName)+L"\n";
    uint64_t check=hash(s.data(),s.size()*sizeof(wchar_t));
    std::vector<unsigned char> b(8+s.size()*sizeof(wchar_t));memcpy(b.data(),&check,8);memcpy(b.data()+8,s.data(),s.size()*sizeof(wchar_t));return b;
}
static bool decode(const std::vector<unsigned char>& b,Settings& c){
    if(b.size()<40||(b.size()-8)%2)return false;
    uint64_t check;memcpy(&check,b.data(),8);if(check!=hash(b.data()+8,b.size()-8))return false;
    S s((const wchar_t*)(b.data()+8),(b.size()-8)/2);
    if(s.find(L'\0')!=S::npos)return false;
    const S magic=L"SWB-SETTINGS-1\n";if(s.substr(0,magic.size())!=magic)return false;
    std::map<S,S> kv;size_t at=magic.size();
    while(at<s.size()){size_t end=s.find(L'\n',at);if(end==S::npos)return false;size_t eq=s.find(L'=',at);if(eq==S::npos||eq>=end)return false;S key=s.substr(at,eq-at);if(kv.count(key))return false;kv[key]=s.substr(eq+1,end-eq-1);at=end+1;}
    Settings candidate;candidate.setupComplete=true; // Existing installations skip first-use guidance.
    auto optionalNumber=[&](const S& key,int limit,int& output){
        auto it=kv.find(key);if(it==kv.end())return true;
        if(!number(it->second,0,limit,output))return false;
        kv.erase(it);return true;
    };
    if(!optionalNumber(L"theme",3,candidate.theme)||!optionalNumber(L"smart",1,candidate.smart)
        ||!optionalNumber(L"alerts",1,candidate.alerts)||!optionalNumber(L"snap",1,candidate.snap)
        ||!optionalNumber(L"edge",1,candidate.edge)||!optionalNumber(L"miniAlpha",100,candidate.miniAlpha)||candidate.miniAlpha<40)return false;
    auto take=[&](S key,S& val,size_t max){
        auto it=kv.find(key);if(it==kv.end())return true;
        val=it->second;kv.erase(it);return val.size()<=max&&val.find(L'\0')==S::npos;
    };
    for(int i=0;i<21;i++){
        if(!take(L"device"+std::to_wstring(i),candidate.devices[i],300))return false;
        if(i<20&&!take(L"alias"+std::to_wstring(i),candidate.aliases[i],24))return false;
    }
    for(int i=0;i<3;i++)if(!optionalNumber(L"shortcut"+std::to_wstring(i),2047,candidate.shortcuts[i]))return false;
    for(int i=0;i<20;i++)if(!optionalNumber(L"display"+std::to_wstring(i),255,candidate.destinations[i]))return false;
    if(kv.size()<8||kv.size()>23||!kv.count(L"path")||!kv.count(L"filter"))return false;
    for(auto& [key,value]:kv)if(key!=L"path"&&key!=L"args"&&key!=L"filter"&&key!=L"width"&&key!=L"height"&&key!=L"count"&&key!=L"delay"&&key!=L"columns"&&key!=L"opacity"&&key!=L"lockRatio"&&key!=L"sharpLaunch"&&key!=L"bossEnabled"&&key!=L"bossKey"&&key!=L"bossMods"&&key!=L"autoUpdates"&&key!=L"wednesdayReminder"&&key!=L"wednesdayFillDay"&&key!=L"setupComplete"&&key!=L"fill"&&key!=L"restoreLayout"&&key!=L"screen"&&key!=L"profile"&&key!=L"profileName")return false;
    if(kv.count(L"fill")&&kv[L"fill"]!=L"1")return false;
    if(kv.count(L"restoreLayout")&&kv[L"restoreLayout"]!=L"1")return false;
    candidate.fill=kv.count(L"fill");candidate.restoreLayout=kv.count(L"restoreLayout");
    if(kv.count(L"screen")&&!number(kv[L"screen"],0,255,candidate.screen))return false;
    if(kv.count(L"profile")&&!number(kv[L"profile"],1,5,candidate.profile))return false;
    candidate.profileName=kv[L"profileName"];
    if(candidate.profileName.size()>24)return false;
    candidate.path=kv[L"path"];candidate.filter=kv[L"filter"];
    if(candidate.path.size()>32000||candidate.filter.empty()||candidate.filter.size()>256)return false;
    if(!number(kv[L"width"],160,7680,candidate.width)||!number(kv[L"height"],90,4320,candidate.height)||!number(kv[L"count"],1,20,candidate.count)||!number(kv[L"delay"],500,10000,candidate.delay)||!number(kv[L"columns"],0,20,candidate.columns)||!number(kv[L"opacity"],20,100,candidate.opacity))return false;
    if(kv.count(L"lockRatio")){int lock;if(!number(kv[L"lockRatio"],0,1,lock))return false;candidate.lockRatio=lock!=0;}
    // Older config files may contain sharpLaunch=0; startup DPI handling is now always enabled.
    if(kv.count(L"sharpLaunch")){int ignored;if(!number(kv[L"sharpLaunch"],0,1,ignored))return false;}
    if(kv.count(L"autoUpdates")){int enabled;if(!number(kv[L"autoUpdates"],0,1,enabled))return false;candidate.autoUpdates=enabled!=0;}
    if(kv.count(L"wednesdayReminder")&&!number(kv[L"wednesdayReminder"],0,99991231,candidate.wednesdayReminder))return false;
    if(kv.count(L"wednesdayFillDay")&&!number(kv[L"wednesdayFillDay"],0,99991231,candidate.wednesdayFillDay))return false;
    if(kv.count(L"setupComplete")){int complete;if(!number(kv[L"setupComplete"],0,1,complete))return false;candidate.setupComplete=complete!=0;}
    if(kv.count(L"bossEnabled")||kv.count(L"bossKey")||kv.count(L"bossMods")){
        int enabled;if(!number(kv[L"bossEnabled"],0,1,enabled)||!number(kv[L"bossKey"],1,254,candidate.bossKey)||!number(kv[L"bossMods"],0,7,candidate.bossMods))return false;candidate.bossEnabled=enabled!=0;
    }
    c=candidate;return true;
}
static bool loadSettings(const S& p,Settings& c,int& source){
    std::vector<unsigned char> b;if(readBytes(p,b)&&decode(b,c)){source=0;return true;}
    if(readBytes(p+L".bak",b)&&decode(b,c)){source=1;return true;}source=2;return false;
}
static bool saveSettings(const S& p,const Settings& c){
    std::vector<unsigned char> old;Settings valid;
    auto b=encode(c);if(b.size()>65536)return false;
    if(readBytes(p,old)&&decode(old,valid)){
        if(b==old)return true;
        if(!atomicWrite(p+L".bak",old.data(),old.size()))return false;
    }
    return atomicWrite(p,b.data(),b.size());
}
static uint64_t birth(DWORD pid){
    HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!h)return 0;
    FILETIME a,b,c,d;uint64_t n=0;if(GetProcessTimes(h,&a,&b,&c,&d))n=((uint64_t)a.dwHighDateTime<<32)|a.dwLowDateTime;CloseHandle(h);return n;
}
static bool valid(const Target& t){DWORD pid=0;GetWindowThreadProcessId(t.hwnd,&pid);return IsWindow(t.hwnd)&&pid==t.pid&&t.born!=0&&birth(pid)==t.born;}
static S processPath(DWORD pid){
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return {};
    wchar_t path[32768];DWORD length=ARRAYSIZE(path);
    S result;
    if(QueryFullProcessImageNameW(process,0,path,&length))result.assign(path,length);
    CloseHandle(process);return result;
}
static S processName(DWORD pid){
    auto path=processPath(pid);
    if(path.empty())return L"（无法读取）";
    return path.substr(path.find_last_of(L"\\/")+1);
}
static Target targetOf(HWND w){Target t;t.hwnd=w;GetWindowThreadProcessId(w,&t.pid);t.born=birth(t.pid);t.title=text(w);t.process=processName(t.pid);return t;}
static bool matches(const S& a,const S& b,const S& filters){
    (void)a;S hay=lower(b), f=lower(filters);size_t at=0;
    while(at<=f.size()){size_t end=f.find(L';',at);if(end==S::npos)end=f.size();S part=f.substr(at,end-at);while(!part.empty()&&iswspace(part.front()))part.erase(part.begin());while(!part.empty()&&iswspace(part.back()))part.pop_back();if(!part.empty()&&hay.find(part)!=S::npos)return true;at=end+1;}return false;
}
struct DiskHidden {uint64_t hwnd,born;uint32_t pid,reserved;};
static bool saveHidden(){
    std::vector<DiskHidden> rows;for(auto& [h,t]:hidden)if(valid(t))rows.push_back({(uint64_t)(uintptr_t)h,t.born,t.pid,0});for(auto& [h,t]:hiddenCompanions)if(valid(t))rows.push_back({(uint64_t)(uintptr_t)h,t.born,t.pid,1});
    std::vector<unsigned char> b(8+rows.size()*sizeof(DiskHidden));if(!rows.empty())memcpy(b.data()+8,rows.data(),b.size()-8);uint64_t check=hash(b.data()+8,b.size()-8);memcpy(b.data(),&check,8);return atomicWrite(configDir+L"\\hidden.dat",b.data(),b.size());
}
static void loadHidden(){
    std::vector<unsigned char> b;if(!readBytes(configDir+L"\\hidden.dat",b)||b.size()<8||(b.size()-8)%sizeof(DiskHidden)||b.size()>8+256*sizeof(DiskHidden))return;
    uint64_t check;memcpy(&check,b.data(),8);if(check!=hash(b.data()+8,b.size()-8))return;
    for(size_t at=8;at<b.size();at+=sizeof(DiskHidden)){DiskHidden d;memcpy(&d,b.data()+at,sizeof(d));Target t;t.hwnd=(HWND)(uintptr_t)d.hwnd;t.pid=d.pid;t.born=d.born;if(valid(t)&&!IsWindowVisible(t.hwnd)){t.title=text(t.hwnd);t.process=processName(t.pid);if(d.reserved)hiddenCompanions[t.hwnd]=t;else hidden[t.hwnd]=t;}}
}
struct CompanionScan {const Target* root;std::vector<Target>* rows;};
static bool ownerIs(HWND window,HWND root){HWND owner=GetWindow(window,GW_OWNER);for(int depth=0;owner&&depth<16;depth++,owner=GetWindow(owner,GW_OWNER))if(owner==root)return true;return false;}
static BOOL CALLBACK scanCompanions(HWND window,LPARAM context){auto scan=(CompanionScan*)context;if(window==scan->root->hwnd||!IsWindowVisible(window))return TRUE;DWORD pid=0;GetWindowThreadProcessId(window,&pid);if(pid!=scan->root->pid)return TRUE;LONG_PTR ex=GetWindowLongPtrW(window,GWL_EXSTYLE);if(ownerIs(window,scan->root->hwnd)||(ex&WS_EX_TOPMOST)){auto target=targetOf(window);if(valid(target)&&target.born==scan->root->born)scan->rows->push_back(target);}return TRUE;}
static std::vector<Target> companions(const Target& root){std::vector<Target> rows;if(!valid(root))return rows;CompanionScan scan{&root,&rows};EnumWindows(scanCompanions,(LPARAM)&scan);return rows;}
static BOOL CALLBACK enumTarget(HWND w,LPARAM p){
    if(w==mainWindow||GetWindow(w,GW_OWNER)||!GetWindowTextLengthW(w))return TRUE;
    RECT rect{};if((GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_TOOLWINDOW)||!GetWindowRect(w,&rect)||rect.right-rect.left<80||rect.bottom-rect.top<60)return TRUE;
    BOOL cloaked=FALSE;DwmGetWindowAttribute(w,DWMWA_CLOAKED,&cloaked,sizeof(cloaked));if(cloaked)return TRUE;
    Target t=targetOf(w);if(t.pid==GetCurrentProcessId()||!t.born||(slintHost&&lower(t.process)==L"鼠卫兵.exe"))return TRUE;
    if(matches(t.title,t.process,*(S*)p))targets.push_back(t);return TRUE;
}
static void finishVolumeEdit(bool cancel=false){if(!rowVolumeEditor||!(GetWindowLongPtrW(rowVolumeEditor,GWL_STYLE)&WS_VISIBLE))return;S input=text(rowVolumeEditor);ShowWindow(rowVolumeEditor,SW_HIDE);if(cancel||!valid(volumeTarget))return;rowVolumes[{volumeTarget.pid,volumeTarget.born}]=input;for(int i=0;i<(int)targets.size();i++)if(targets[i].pid==volumeTarget.pid&&targets[i].born==volumeTarget.born)ListView_SetItemText(listWindow,i,4,input.data());}
static LRESULT CALLBACK volumeEditProc(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR){if(msg==WM_GETDLGCODE)return DLGC_WANTALLKEYS;if(msg==WM_KEYDOWN&&(wp==VK_RETURN||wp==VK_ESCAPE||wp==VK_TAB)){finishVolumeEdit(wp==VK_ESCAPE);SetFocus(listWindow);return 0;}if(msg==WM_KILLFOCUS)finishVolumeEdit();return DefSubclassProc(w,msg,wp,lp);}
static void editRowVolume(int index){
    if(index<0||index>=(int)targets.size()||!valid(targets[index]))return;finishVolumeEdit();volumeTarget=targets[index];RECT r{};ListView_GetSubItemRect(listWindow,index,4,LVIR_BOUNDS,&r);
    if(!rowVolumeEditor){rowVolumeEditor=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|ES_NUMBER|ES_AUTOHSCROLL,0,0,1,1,listWindow,(HMENU)(INT_PTR)Volume,instance,nullptr);SendMessageW(rowVolumeEditor,WM_SETFONT,(WPARAM)bodyFont,TRUE);SendMessageW(rowVolumeEditor,EM_SETLIMITTEXT,3,0);SendMessageW(rowVolumeEditor,EM_SETCUEBANNER,0,(LPARAM)L"0–100");SetWindowSubclass(rowVolumeEditor,volumeEditProc,1,0);}
    wchar_t value[32]{};ListView_GetItemText(listWindow,index,4,value,32);int level=0;SetWindowTextW(rowVolumeEditor,number(value,0,100,level)?value:L"");MoveWindow(rowVolumeEditor,r.left,r.top,r.right-r.left,r.bottom-r.top,TRUE);ShowWindow(rowVolumeEditor,SW_SHOW);SetFocus(rowVolumeEditor);SendMessageW(rowVolumeEditor,EM_SETSEL,0,-1);
}
static void applyRowVolume(int index){
    finishVolumeEdit();if(index<0||index>=(int)targets.size())return;auto target=targets[index];if(!valid(target)){status(L"客户端身份已失效，请刷新窗口列表。");return;}wchar_t input[32]{};ListView_GetItemText(listWindow,index,4,input,32);int level=0;if(!number(input,0,100,level)){status(L"请先在该行音量列填写 0–100，再点击该行“应用”。");editRowVolume(index);return;}
    auto result=audio::change([&](DWORD pid){return pid==target.pid&&valid(target);},false,level);status(result.changed?L"已将 PID "+std::to_wstring(target.pid)+L" 的独立音频会话设为 "+std::to_wstring(level)+L"%。":result.shared?L"该客户端使用共享音频会话，未修改；请在游戏内设置声音。":L"未找到可调整的独立声音会话，请让该客户端播放声音后重试。");
}
static void summary(){
    int checked=0;
    for(int i=0;i<ListView_GetItemCount(listWindow);i++)if(ListView_GetCheckState(listWindow,i))checked++;
    S badge=std::to_wstring(targets.size())+L" 个客户端";
    if(checked!=(int)targets.size())badge+=L" · 已选 "+std::to_wstring(checked);
    set(ClientBadge,badge);
}
static void checkExits(const std::vector<Target>& previous);
static std::vector<Target> customOrder;
static bool sameClient(const Target& a,const Target& b){return a.hwnd==b.hwnd&&a.pid==b.pid&&a.born==b.born;}
static void refresh(bool changesOnly=false){
    finishVolumeEdit();
    std::set<HWND> old;for(int i=0;i<ListView_GetItemCount(listWindow);i++)if(ListView_GetCheckState(listWindow,i)){LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=i;ListView_GetItem(listWindow,&item);old.insert((HWND)item.lParam);}
    std::set<HWND> known;for(auto& t:targets)known.insert(t.hwnd);
    auto previous=std::move(targets);
    S filter=value(Filter);targets.clear();EnumWindows(enumTarget,(LPARAM)&filter);
    auto add=[](const Target& t){if(!valid(t))return;for(auto& x:targets)if(x.hwnd==t.hwnd)return;targets.push_back(t);};
    manualTargets.erase(std::remove_if(manualTargets.begin(),manualTargets.end(),[](const Target& t){return !valid(t);}),manualTargets.end());
    for(auto& t:manualTargets)add(t);for(auto& [h,t]:hidden)add(t);
    std::sort(targets.begin(),targets.end(),[](const Target& a,const Target& b){return a.born!=b.born?a.born<b.born:(uintptr_t)a.hwnd<(uintptr_t)b.hwnd;});
    if(!customOrder.empty()){
        auto rank=[](const Target& t){return std::find_if(customOrder.begin(),customOrder.end(),[&](auto& x){return sameClient(x,t);});};
        std::stable_sort(targets.begin(),targets.end(),[&](auto& a,auto& b){return rank(a)<rank(b);});
        customOrder=targets;
    }
    if(slintHost&&cfg.alerts)checkExits(previous);
    for(auto it=rowVolumes.begin();it!=rowVolumes.end();)
        if(birth(it->first.first)!=it->first.second)it=rowVolumes.erase(it);else ++it;
    if(changesOnly&&targets.size()==previous.size()&&std::equal(targets.begin(),targets.end(),previous.begin(),
        [](const Target& a,const Target& b){return a.hwnd==b.hwnd&&a.pid==b.pid&&a.born==b.born&&a.title==b.title;}))return;
    loadingList=true;SendMessageW(listWindow,WM_SETREDRAW,FALSE,0);ListView_DeleteAllItems(listWindow);
    int i=0;for(auto& t:targets){LVITEMW item{};item.mask=LVIF_TEXT|LVIF_PARAM;item.iItem=i;item.pszText=t.title.data();item.lParam=(LPARAM)t.hwnd;ListView_InsertItem(listWindow,&item);
        ListView_SetItemText(listWindow,i,1,t.process.data());S state=IsWindowVisible(t.hwnd)?(IsIconic(t.hwnd)?L"已最小化":L"显示中"):L"已隐藏";ListView_SetItemText(listWindow,i,2,state.data());
        RECT r{};GetClientRect(t.hwnd,&r);S size=std::to_wstring(r.right)+L" × "+std::to_wstring(r.bottom);ListView_SetItemText(listWindow,i,3,size.data());
        auto key=std::make_pair(t.pid,t.born);auto draft=rowVolumes.find(key);auto info=detailsOpen?audio::inspect(t.pid):audio::Result{};if(detailsOpen&&IsWindowVisible(t.hwnd)&&!IsIconic(t.hwnd)){
            bool pinned=GetWindowLongPtrW(t.hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST;
            if(pinned||info.muted){
                state=pinned?(info.muted?L"置顶 静音":L"已置顶"):L"已静音";
                ListView_SetItemText(listWindow,i,2,state.data());
            }
        }
        S volume=draft!=rowVolumes.end()?draft->second:info.level>=0?std::to_wstring(info.level):info.shared?L"共享":info.level==-2?L"混合":L"—";ListView_SetItemText(listWindow,i,4,volume.data());ListView_SetItemText(listWindow,i,5,(LPWSTR)L"应用");
        ListView_SetCheckState(listWindow,i,old.count(t.hwnd)||!known.count(t.hwnd));i++;}
    SendMessageW(listWindow,WM_SETREDRAW,TRUE,0);InvalidateRect(listWindow,nullptr,TRUE);loadingList=false;
    summary();
    if(slintHost)slintRows();
}
static std::vector<Target> selected(){
    std::vector<Target> out;for(int i=0;i<(int)targets.size();i++)if(ListView_GetCheckState(listWindow,i)&&valid(targets[i]))out.push_back(targets[i]);return out;
}
static bool capture(const Target& t){
    auto it=saved.find(t.hwnd);if(it!=saved.end()&&valid(it->second.target))return true;
    Saved s;s.target=t;s.ex=GetWindowLongPtrW(t.hwnd,GWL_EXSTYLE);
    if(s.ex&WS_EX_LAYERED)s.hasAlpha=GetLayeredWindowAttributes(t.hwnd,&s.color,&s.alpha,&s.flags)!=0;
    saved[t.hwnd]=s;return true;
}
static S winError(DWORD error){
    if(error==ERROR_ACCESS_DENIED)return L"权限不足：若游戏以管理员运行，请让鼠卫兵使用相同权限。";
    return L"Windows 错误 "+std::to_wstring(error)+L"。";
}
static int gameHeight(int width){return (int)(((int64_t)width*9+15)/16);}
static int gameWidth(int height){return (int)((int64_t)height*16/9);}
static bool collect(Settings& c,bool notify=true){
    c=cfg;c.path=value(Path);c.filter=value(Filter);
    int screen=(int)SendMessageW(controls[Screen],CB_GETCURSEL,0,0);
    c.screen=screen>=0?screen+1:0;
    if(screen>=0&&screen<(int)monitors.size())c.devices[20]=monitors[screen].device;
    c.columns=0;c.lockRatio=SendMessageW(controls[LockRatio],BM_GETCHECK,0,0)==BST_CHECKED;
    const wchar_t* error=nullptr;
    if(!number(value(Count),1,20,c.count))error=L"启动数量请填写 1–20。";
    else if(!number(value(Width),160,7680,c.width))error=L"窗口宽度请填写 160–7680。";
    else if(!number(value(Height),90,4320,c.height))error=L"窗口高度请填写 90–4320。";
    else if(!number(value(Delay),500,10000,c.delay))error=L"请在「工具 → 常规设置」中将启动间隔设为 500–10000 毫秒。";
    else if(!number(value(Opacity),20,100,c.opacity))error=L"请在「高级设置」中将不透明度设为 20–100%。";
    else if(c.filter.empty()||c.filter.size()>256)error=L"请在「高级设置」中填写筛选词，长度为 1–256 个字符。";
    if(error){
        if(notify)promptBox(dialogOwner(),error,L"鼠卫兵 · 输入检查",MB_OK|MB_ICONINFORMATION);
        return false;
    }
    if(c.lockRatio){c.height=gameHeight(c.width);sizingFields=true;set(Height,std::to_wstring(c.height));sizingFields=false;}
    return true;
}
static void persist(){Settings c;if(collect(c,false)){cfg=c;if(!saveSettings(configPath,cfg))status(L"配置保存失败；本次窗口操作仍可使用。请检查磁盘空间和用户目录权限。");}}
static BOOL CALLBACK enumMonitor(HMONITOR h,HDC,LPRECT,LPARAM){MONITORINFOEXW m{};m.cbSize=sizeof(m);if(GetMonitorInfoW(h,&m)){S name=L"屏幕 "+std::to_wstring(monitors.size()+1)+L" · "+std::to_wstring(m.rcWork.right-m.rcWork.left)+L"×"+std::to_wstring(m.rcWork.bottom-m.rcWork.top);if(m.dwFlags&MONITORINFOF_PRIMARY)name+=L"（主屏）";DISPLAY_DEVICEW dev{sizeof(dev)};
    S device=EnumDisplayDevicesW(m.szDevice,0,&dev,EDD_GET_DEVICE_INTERFACE_NAME)?dev.DeviceID:m.szDevice;
    monitors.push_back({h,m.rcWork,name,device});}return TRUE;}
static void screens(){monitors.clear();EnumDisplayMonitors(nullptr,nullptr,enumMonitor,0);SendMessageW(controls[Screen],CB_RESETCONTENT,0,0);int select=0;auto current=MonitorFromWindow(mainWindow,MONITOR_DEFAULTTONEAREST);for(size_t i=0;i<monitors.size();i++){SendMessageW(controls[Screen],CB_ADDSTRING,0,(LPARAM)monitors[i].name.c_str());if(monitors[i].handle==current)select=(int)i;}if(cfg.devices[20].empty()&&cfg.screen>0&&cfg.screen<=(int)monitors.size())select=cfg.screen-1;
    for(int i=0;i<(int)monitors.size();i++)if(!cfg.devices[20].empty()&&monitors[i].device==cfg.devices[20])select=i;SendMessageW(controls[Screen],CB_SETCURSEL,select,0);}
static std::vector<Cell> stackRight(const std::vector<SIZE>& sizes,RECT work){
    std::vector<Cell> cells;if(sizes.empty()||sizes.size()>256)return cells;
    int right=work.right,y=work.top,columnWidth=0;const int gap=8;
    for(auto size:sizes){
        if(size.cx<=0||size.cy<=0||size.cx>work.right-work.left||size.cy>work.bottom-work.top)return {};
        if(y!=work.top&&y+size.cy>work.bottom){right-=columnWidth+gap;y=work.top;columnWidth=0;}
        if(right-size.cx<work.left)return {};
        cells.push_back({right-size.cx,y,(int)size.cx,(int)size.cy});y+=size.cy+gap;columnWidth=std::max(columnWidth,(int)size.cx);
    }return cells;
}
static void stopArrangement(){
    KillTimer(mainWindow,4);arrangement={};
    if(controls.count(Arrange))EnableWindow(controls[Arrange],TRUE);
}
static bool clientResize(const Target& t,int width,int height);
struct UndoItem {Target t;WINDOWPLACEMENT placement;};
static std::vector<UndoItem> undoItems;
static void rememberUndo(const std::vector<Target>& rows){
    std::vector<UndoItem> next;
    for(auto& t:rows){
        WINDOWPLACEMENT wp{sizeof(wp)};
        if(valid(t)&&GetWindowPlacement(t.hwnd,&wp))next.push_back({t,wp});
    }
    undoItems=std::move(next);
}
static void undoLast(){
    stopArrangement();int count=0;
    for(auto& x:undoItems)if(valid(x.t)){
        x.placement.flags|=WPF_ASYNCWINDOWPLACEMENT;
        if(SetWindowPlacement(x.t.hwnd,&x.placement))count++;
    }
    undoItems.clear();
    status(count?L"已请求恢复 "+std::to_wstring(count)+L" 个窗口。":L"没有可撤销的排列。");
    SetTimer(mainWindow,3,350,nullptr);
}
static bool beginArrangement(const std::vector<Target>& rows,HMONITOR monitor,int width=0,int height=0){
    if(!arrangement.rows.empty())return false;
    for(auto& t:rows)if(!valid(t)||!capture(t)){status(L"窗口已关闭或无法读取，取消排列。");return false;}
    rememberUndo(rows);
    arrangement.rows=rows;arrangement.monitor=monitor;
    arrangement.width=width;arrangement.height=height;arrangement.resizing=width>0&&height>0;
    // Restore first, then measure after the target has handled the asynchronous request.
    for(auto& t:rows)if(IsIconic(t.hwnd)||IsZoomed(t.hwnd))ShowWindowAsync(t.hwnd,SW_RESTORE);
    if(arrangement.resizing)for(auto& t:rows){RECT c{};GetClientRect(t.hwnd,&c);if(c.right==width&&c.bottom==height)continue;if(!clientResize(t,width,height)){DWORD e=GetLastError();stopArrangement();status(L"应用尺寸失败。"+winError(e));return false;}}
    EnableWindow(controls[Arrange],FALSE);SetTimer(mainWindow,4,150,nullptr);
    status(arrangement.resizing?L"正在应用尺寸，等待游戏响应后排列…":L"正在排列 · 保持窗口当前大小…");return true;
}
static void arrangementTick(){
    if(arrangement.rows.empty()){stopArrangement();return;}
    if(++arrangement.ticks>(arrangement.resizing?24:12)){bool resizing=arrangement.resizing;stopArrangement();status(resizing?L"游戏未接受设定尺寸，已取消排列；请检查窗口模式或尝试较小尺寸。":L"窗口位置未稳定；客户端可能限制移动，请使用窗口模式后重试。");return;}
    if(arrangement.resizing){
        bool ready=true;for(auto& t:arrangement.rows){RECT c{};if(!valid(t)){stopArrangement();status(L"窗口已关闭，取消排列。");return;}if(IsIconic(t.hwnd)||IsZoomed(t.hwnd)||!GetClientRect(t.hwnd,&c)||abs(c.right-arrangement.width)>1||abs(c.bottom-arrangement.height)>1)ready=false;}
        arrangement.stable=ready?arrangement.stable+1:0;
        if(arrangement.stable<2)return;
        arrangement.resizing=false;arrangement.ticks=0;arrangement.stable=0;
    }
    MONITORINFO info{sizeof(info)};
    if(!GetMonitorInfoW(arrangement.monitor,&info)){stopArrangement();status(L"所选屏幕已断开，请重新选择。");return;}
    std::vector<RECT> rects;std::vector<SIZE> sizes;
    for(auto& t:arrangement.rows){
        RECT r{};
        if(!valid(t)||!GetWindowRect(t.hwnd,&r)){stopArrangement();status(L"窗口已关闭或无法读取，取消排列。");return;}
        if(IsIconic(t.hwnd)||IsZoomed(t.hwnd))return;
        rects.push_back(r);sizes.push_back({r.right-r.left,r.bottom-r.top});
    }
    // Use measured outer bounds, including the game's own frame, in screen pixels.
    std::vector<Cell> cells;
    if(arrangement.routes.empty())cells=stackRight(sizes,info.rcWork);
    else{
        std::map<HMONITOR,std::vector<size_t>> groups;
        for(size_t i=0;i<sizes.size();i++)groups[arrangement.routes[i]].push_back(i);
        cells.resize(sizes.size());
        for(auto& [monitor,indices]:groups){
            MONITORINFO dest{sizeof(dest)};
            if(!GetMonitorInfoW(monitor,&dest)){stopArrangement();status(L"目标屏幕已断开，请重新分配。");return;}
            std::vector<SIZE> group;
            for(auto i:indices)group.push_back(sizes[i]);
            auto placed=stackRight(group,dest.rcWork);
            if(placed.size()!=indices.size()){cells.clear();break;}
            for(size_t j=0;j<indices.size();j++)cells[indices[j]]=placed[j];
        }
    }
    if(cells.size()!=arrangement.rows.size()){stopArrangement();status(L"当前窗口大小无法全部放入屏幕；请先应用较小尺寸或减少选择。");return;}
    bool settled=true;
    for(size_t k=0;k<cells.size();k++){
        auto& cell=cells[k];auto& r=rects[k];auto& t=arrangement.rows[k];
        if(r.left==cell.x&&r.top==cell.y)continue;
        settled=false;SetLastError(0);
        // Arrangement must never request a resize, including on repeated clicks.
        if(!SetWindowPos(t.hwnd,nullptr,cell.x,cell.y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS)){
            DWORD error=GetLastError();stopArrangement();status(L"排列失败。"+winError(error));return;
        }
    }
    arrangement.stable=settled?arrangement.stable+1:0;
    if(arrangement.stable>=2){int count=(int)arrangement.rows.size();stopArrangement();status(L"右侧纵向排列完成 · "+std::to_wstring(count)+L" 个窗口，保持当前大小。");refresh();}
}
static int pairedDimension(int n,int from,int to){return (int)(((int64_t)n*to+from/2)/from);}
static void sizeChanged(int id){
    if(sizingFields||!controls.count(LockRatio)||SendMessageW(controls[LockRatio],BM_GETCHECK,0,0)!=BST_CHECKED)return;
    int n;if(!number(value(id),id==Width?160:90,id==Width?7680:4320,n))return;
    int paired=id==Width?gameHeight(n):gameWidth(n);
    sizingFields=true;set(id==Width?Height:Width,std::to_wstring(paired));sizingFields=false;
}
static SIZE outerSize(const Target& t,int width,int height){
    RECT r{0,0,width,height};DWORD style=(DWORD)GetWindowLongPtrW(t.hwnd,GWL_STYLE)&~(WS_MINIMIZE|WS_MAXIMIZE),ex=(DWORD)GetWindowLongPtrW(t.hwnd,GWL_EXSTYLE);
    using AdjustDpi=BOOL(WINAPI*)(LPRECT,DWORD,BOOL,DWORD,UINT);using DpiFor=UINT(WINAPI*)(HWND);
    auto user=GetModuleHandleW(L"user32.dll");auto adjust=(AdjustDpi)GetProcAddress(user,"AdjustWindowRectExForDpi");auto forWindow=(DpiFor)GetProcAddress(user,"GetDpiForWindow");
    BOOL ok=adjust&&forWindow?adjust(&r,style,GetMenu(t.hwnd)!=nullptr,ex,forWindow(t.hwnd)):AdjustWindowRectEx(&r,style,GetMenu(t.hwnd)!=nullptr,ex);
    return ok?SIZE{r.right-r.left,r.bottom-r.top}:SIZE{0,0};
}
static bool clientResize(const Target& t,int width,int height){
    if(!capture(t))return false;SetLastError(0);SIZE size=outerSize(t,width,height);if(size.cx<=0||size.cy<=0)return false;
    if(IsIconic(t.hwnd)||IsZoomed(t.hwnd))ShowWindowAsync(t.hwnd,SW_RESTORE);
    return SetWindowPos(t.hwnd,nullptr,0,0,size.cx,size.cy,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS)!=0;
}
static bool transparency(const Target& t,int percent){
    if(!capture(t))return false;auto& s=saved[t.hwnd];LONG_PTR ex=GetWindowLongPtrW(t.hwnd,GWL_EXSTYLE);
    // Per-pixel layered windows cannot be safely converted with this API.
    if((s.ex&WS_EX_LAYERED)&&!s.hasAlpha){SetLastError(ERROR_NOT_SUPPORTED);return false;}
    if(percent==100&&!(s.ex&WS_EX_LAYERED)){
        SetLastError(0);LONG_PTR previous=SetWindowLongPtrW(t.hwnd,GWL_EXSTYLE,ex&~WS_EX_LAYERED);bool ok=previous!=0||GetLastError()==0;if(ok)RedrawWindow(t.hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN);return ok;
    }
    if(!(ex&WS_EX_LAYERED)){SetLastError(0);LONG_PTR previous=SetWindowLongPtrW(t.hwnd,GWL_EXSTYLE,ex|WS_EX_LAYERED);if(!previous&&GetLastError())return false;}
    DWORD flags=LWA_ALPHA|(s.hasAlpha?(s.flags&LWA_COLORKEY):0);bool ok=SetLayeredWindowAttributes(t.hwnd,s.color,(BYTE)((percent*255+50)/100),flags)!=0;
    if(!ok&&!(ex&WS_EX_LAYERED))SetWindowLongPtrW(t.hwnd,GWL_EXSTYLE,ex);return ok;
}
static void report(const S& action,int ok,int total,DWORD error=0){status(action+L"：成功 "+std::to_wstring(ok)+L" / "+std::to_wstring(total)+(ok<total?L"。"+winError(error):L"。"));}
static void operate(int action,const Target* single=nullptr){
    if(action==Arrange&&!arrangement.rows.empty())return;
    if(action!=Arrange)stopArrangement();
    refresh();auto rows=single?(valid(*single)?std::vector<Target>{*single}:std::vector<Target>{}):selected();if(rows.empty()){status(L"未选中游戏窗口；可展开窗口选择或手动添加。");return;}
    Settings c;if(!collect(c))return;cfg=c;int ok=0;DWORD error=0;
    if(action==Arrange){int i=(int)SendMessageW(controls[Screen],CB_GETCURSEL,0,0);if(i<0||i>=(int)monitors.size()){status(L"请先选择有效屏幕。");return;}
        if(beginArrangement(rows,monitors[i].handle,c.width,c.height)){
            for(size_t j=0;j<targets.size();j++){
                auto& t=targets[j];
                if(!ListView_GetCheckState(listWindow,(int)j)||!valid(t))continue;
                int id=j<20?cfg.destinations[j]:0;
                if(j<20&&!cfg.devices[j].empty()){
                    id=0;for(int k=0;k<(int)monitors.size();k++)if(monitors[k].device==cfg.devices[j])id=k+1;
                }
                arrangement.routes.push_back(id>0&&id<=(int)monitors.size()?monitors[id-1].handle:monitors[i].handle);
            }
            if(arrangement.routes.size()!=rows.size()){stopArrangement();status(L"客户端列表已变化，请刷新后重试。");return;}
        }
    }else if(action==Hide){
        auto previous=hidden;auto previousCompanions=hiddenCompanions;std::vector<Target> overlays;for(auto& t:rows)if(IsWindowVisible(t.hwnd)){hidden[t.hwnd]=t;auto related=companions(t);for(auto& extra:related){hiddenCompanions[extra.hwnd]=extra;overlays.push_back(extra);}}
        // Journal identities before hiding so a process crash remains recoverable.
        if(!saveHidden()){hidden=previous;hiddenCompanions=previousCompanions;status(L"无法保存隐藏恢复记录，已取消隐藏操作。");return;}
        for(auto& t:overlays)if(valid(t))ShowWindowAsync(t.hwnd,SW_HIDE);for(auto& t:rows){if(!IsWindowVisible(t.hwnd)){ok++;continue;}SetLastError(0);ShowWindowAsync(t.hwnd,SW_HIDE);ok++;}report(L"已发送隐藏请求",ok,(int)rows.size());
    }else if(action==Show){
        for(auto& t:rows){ShowWindowAsync(t.hwnd,SW_SHOW);for(auto& [hwnd,extra]:hiddenCompanions)if(extra.pid==t.pid&&extra.born==t.born&&valid(extra))ShowWindowAsync(hwnd,SW_SHOW);ok++;}report(L"已发送显示请求",ok,(int)rows.size());
        // Keep journal until visibility is confirmed or process exits.
    }else {
        for(auto& t:rows){SetLastError(0);bool good=action==Resize?clientResize(t,c.width,c.height):transparency(t,c.opacity);if(good)ok++;else error=GetLastError();}report(action==Resize?L"已发送客户区尺寸调整请求":L"不透明度调整",ok,(int)rows.size(),error);
    }
    persist();SetTimer(mainWindow,3,350,nullptr);
}
static int sendCloseRequests(const std::vector<Target>& rows,bool confirmed){
    if(!confirmed)return 0;int count=0;std::set<HWND> seen;
    for(auto& t:rows)if(t.pid!=GetCurrentProcessId()&&valid(t)&&seen.insert(t.hwnd).second){if(!IsWindowVisible(t.hwnd))ShowWindowAsync(t.hwnd,SW_SHOW);if(PostMessageW(t.hwnd,WM_CLOSE,0,0))count++;}return count;
}
static S boundedControlText(HWND w){wchar_t buffer[256]{};DWORD_PTR result=0;if(!SendMessageTimeoutW(w,WM_GETTEXT,256,(LPARAM)buffer,SMTO_ABORTIFHUNG|SMTO_BLOCK,100,&result))return {};return buffer;}
static BOOL CALLBACK findExitPrompt(HWND child,LPARAM context){wchar_t kind[32]{};GetClassNameW(child,kind,32);if(S(kind)==L"Static"){S value=boundedControlText(child);if(value==L"确定要离开吗?"||value==L"确定要离开吗？")*(bool*)context=true;}return TRUE;}
static HWND exitConfirmButton(HWND dialog,const Target& game){
    if(!valid(game)||!IsWindowVisible(dialog))return nullptr;DWORD pid=0;GetWindowThreadProcessId(dialog,&pid);if(pid!=game.pid)return nullptr;
    wchar_t kind[32]{};GetClassNameW(dialog,kind,32);if(S(kind)!=L"#32770"||text(dialog)!=L"退出游戏")return nullptr;
    HWND owner=GetWindow(dialog,GW_OWNER);int depth=0;while(owner&&owner!=game.hwnd&&depth++<16)owner=GetWindow(owner,GW_OWNER);if(owner!=game.hwnd)return nullptr;
    bool prompt=false;EnumChildWindows(dialog,findExitPrompt,(LPARAM)&prompt);if(!prompt)return nullptr;HWND button=GetDlgItem(dialog,IDOK);if(!button||!IsWindowVisible(button)||!IsWindowEnabled(button))return nullptr;
    GetClassNameW(button,kind,32);S label=boundedControlText(button);if(S(kind)!=L"Button"||(label!=L"确定"&&label!=L"确定(&O)"&&label!=L"&确定"&&label!=L"OK"&&label!=L"&OK"))return nullptr;return valid(game)?button:nullptr;
}
static BOOL CALLBACK confirmExitDialog(HWND dialog,LPARAM context){auto rows=(const std::vector<Target>*)context;if(confirmedDialogs.count(dialog))return TRUE;for(auto& game:*rows)if(HWND button=exitConfirmButton(dialog,game)){if(PostMessageW(button,BM_CLICK,0,0))confirmedDialogs.insert(dialog);break;}return TRUE;}
static void closeTick(){bool any=false;for(auto& game:closingWindows)if(valid(game))any=true;if(!any||GetTickCount64()>closeDeadline){KillTimer(mainWindow,7);closingWindows.clear();confirmedDialogs.clear();EnableWindow(controls[CloseAll],TRUE);refresh();status(any?L"部分窗口尚未退出；无法识别的确认框请手动处理。":L"关闭完成。");return;}EnumWindows(confirmExitDialog,(LPARAM)&closingWindows);}
static std::set<std::pair<DWORD,uint64_t>> expectedExits;
static void beginClose(const std::vector<Target>& rows){expectedExits.clear();for(auto& t:rows)expectedExits.insert({t.pid,t.born});sendCloseRequests(rows,true);closingWindows=rows;confirmedDialogs.clear();closeDeadline=GetTickCount64()+8000;EnableWindow(controls[CloseAll],FALSE);SetTimer(mainWindow,7,250,nullptr);status(L"正在关闭客户端并确认退出…");}
struct FixtureWindow {DWORD pid;HWND hwnd{};};
static BOOL CALLBACK findFixtureWindow(HWND window,LPARAM context){auto fixture=(FixtureWindow*)context;DWORD pid=0;GetWindowThreadProcessId(window,&pid);if(pid==fixture->pid&&text(window)==L"鼠卫兵多开测试窗口"){fixture->hwnd=window;return FALSE;}return TRUE;}
struct CaptionSearch {const wchar_t* caption;bool found=false;};
static BOOL CALLBACK findChildCaption(HWND window,LPARAM context){auto search=(CaptionSearch*)context;if(text(window)==search->caption){search->found=true;return FALSE;}return TRUE;}
static bool childHasCaption(HWND parent,const wchar_t* caption){CaptionSearch search{caption};EnumChildWindows(parent,findChildCaption,(LPARAM)&search);return search.found;}
static void stopStartup(){
    KillTimer(mainWindow,1);KillTimer(mainWindow,6);
    launchRemaining=0;fillingStartup=false;startupWindows.clear();
    EnableWindow(controls[Launch],TRUE);
    if(slintHost)slintLaunchState();
}
static std::vector<Target> extraClients(const std::vector<Target>&);
static void closeAllGames(int mode=2){
    if(!closingWindows.empty())return;
    refresh();auto rows=mode==0?selected():mode==1?extraClients(targets):targets;if(rows.empty()){status(L"没有可关闭的游戏窗口。");return;}
    S message=S(mode==0?L"关闭选中窗口":mode==1?L"保留首个客户端，关闭其余客户端":L"关闭全部（含未选和隐藏窗口）")+L" — 确认关闭 "+std::to_wstring(rows.size())+L" 个游戏窗口？\n鼠卫兵会自动确认这些窗口的“退出游戏 / 确定要离开吗？”提示。\n未保存进度可能丢失。\n\n";
    for(size_t i=0;i<rows.size()&&i<8;i++)message+=rows[i].title+L"（"+rows[i].process+L"）\n";
    if(promptBox(dialogOwner(),message.c_str(),L"鼠卫兵 · 关闭游戏",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES)return;
    stopArrangement();stopStartup();
    beginClose(rows);
}
static int reminderDay(const SYSTEMTIME& now){return now.wYear*10000+now.wMonth*100+now.wDay;}
static bool fillDue(const Settings& settings,const SYSTEMTIME& now){return settings.wednesdayFillDay!=0&&settings.wednesdayFillDay==reminderDay(now);}
static int launchCount(const Settings& settings,const SYSTEMTIME& now,int existing){return (settings.fill||fillDue(settings,now))?std::max(0,settings.count-existing):settings.count;}
static bool reminderDue(const Settings& settings,const SYSTEMTIME& now,int existing){return now.wDayOfWeek==3&&now.wHour>=9&&settings.count+existing>1&&settings.wednesdayReminder!=reminderDay(now);}
static std::vector<Target> extraClients(const std::vector<Target>& rows){std::vector<Target> extras;std::set<std::pair<DWORD,uint64_t>> seen;for(auto& row:rows)if(valid(row)&&seen.insert({row.pid,row.born}).second){if(seen.size()>1)extras.push_back(row);}return extras;}
static S ccPlayerPath(const S& game){
    const auto directory=folderOf(game);
    if(directory.empty()||lower(game.substr(directory.size()+1))!=L"onmyoji.exe")return {};
    return directory+L"\\cclive_bin\\CCVideoPlayer.exe";
}
static bool belongsToCcPlayer(const Target& game,const S& expected,DWORD reportedParent,uint64_t created,uint64_t snapshotStart,const S& image){
    return reportedParent==game.pid&&game.born&&created>=game.born&&created<=snapshotStart&&!expected.empty()
        &&CompareStringOrdinal(expected.c_str(),-1,image.c_str(),-1,TRUE)==CSTR_EQUAL;
}
struct CcAudioProcess {DWORD pid;uint64_t born;Target game;};
static std::vector<CcAudioProcess> ccAudioProcesses(const std::vector<Target>& selectedGames){
    std::vector<CcAudioProcess> result;
    std::map<DWORD,std::pair<Target,S>> games;
    for(const auto& game:selectedGames){
        if(lower(game.process)!=L"onmyoji.exe"||!valid(game))continue;
        auto path=ccPlayerPath(processPath(game.pid));
        if(!path.empty())games.emplace(game.pid,std::make_pair(game,std::move(path)));
    }
    if(games.empty())return result;
    FILETIME now{};GetSystemTimeAsFileTime(&now);
    uint64_t snapshotStart=((uint64_t)now.dwHighDateTime<<32)|now.dwLowDateTime;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snapshot==INVALID_HANDLE_VALUE)return result;
    PROCESSENTRY32W entry{sizeof(entry)};
    if(Process32FirstW(snapshot,&entry))do{
        if(lower(entry.szExeFile)!=L"ccvideoplayer.exe")continue;
        auto parent=games.find(entry.th32ParentProcessID);
        if(parent==games.end())continue;
        auto& [game,path]=parent->second;
        DWORD pid=entry.th32ProcessID;
        uint64_t created=birth(pid);
        if(belongsToCcPlayer(game,path,entry.th32ParentProcessID,created,snapshotStart,processPath(pid))
            &&birth(pid)==created&&valid(game))result.push_back({pid,created,game});
    }while(Process32NextW(snapshot,&entry));
    CloseHandle(snapshot);return result;
}
static void changeAudio(){refresh();auto rows=selected();if(rows.empty()){status(L"请先选择需要调整声音的游戏窗口。");return;}
    auto companions=ccAudioProcesses(rows);
    auto chosen=[&](DWORD pid){
        for(auto& row:rows)if(row.pid==pid&&valid(row))return true;
        for(auto& companion:companions)if(companion.pid==pid&&birth(pid)==companion.born&&valid(companion.game))return true;
        return false;
    };auto result=audio::change(chosen,true);
    if(detailsOpen)refresh();
    status(result.changed?L"已调整 "+std::to_wstring(result.changed)+L" 个所选客户端音频会话。":result.shared?L"客户端共用音频会话，无法分别控制；请使用游戏内声音设置。":L"未找到可单独控制的声音；请让客户端播放声音后重试。");
}
static S sharpCompatibility(const S& previous){
    S result;size_t at=0;
    while(at<previous.size()){
        while(at<previous.size()&&iswspace(previous[at]))at++;
        size_t end=at;while(end<previous.size()&&!iswspace(previous[end]))end++;
        S token=previous.substr(at,end-at),key=lower(token);
        if(!token.empty()&&key!=L"~"&&key!=L"dpiaware"&&key!=L"dpiunaware"&&key!=L"gdidpiscaling"&&key!=L"highdpiaware")result+=token+L" ";
        at=end;
    }
    return result+L"HIGHDPIAWARE";
}
static std::vector<wchar_t> launchEnvironment(bool sharp){
    LPWCH raw=GetEnvironmentStringsW();if(!raw)return {};
    std::vector<S> entries;S previous;
    for(auto p=raw;*p;p+=wcslen(p)+1){S entry=p;if(sharp&&lower(entry).rfind(L"__compat_layer=",0)==0)previous=entry.substr(15);else entries.push_back(entry);}
    FreeEnvironmentStringsW(raw);
    if(sharp)entries.push_back(L"__COMPAT_LAYER="+sharpCompatibility(previous));
    std::sort(entries.begin(),entries.end(),[](const S& a,const S& b){return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_LESS_THAN;});
    std::vector<wchar_t> block;for(auto& entry:entries){block.insert(block.end(),entry.begin(),entry.end());block.push_back(0);}block.push_back(0);if(block.size()==1)block.push_back(0);return block;
}
static bool validBossKey(int key,int mods){
    return key>0&&key<255&&key!=VK_SHIFT&&key!=VK_CONTROL&&key!=VK_MENU&&key!=VK_LWIN&&key!=VK_RWIN&&key!=VK_F12&&(mods&~7)==0&&((mods&(MOD_CONTROL|MOD_ALT))||(key>=VK_F1&&key<=VK_F11));
}
static WORD hotkeyControlValue(int key,int mods){
    BYTE flags=(mods&MOD_CONTROL?HOTKEYF_CONTROL:0)|(mods&MOD_ALT?HOTKEYF_ALT:0)|(mods&MOD_SHIFT?HOTKEYF_SHIFT:0);
    if((MapVirtualKeyW(key,MAPVK_VK_TO_VSC_EX)&0xff00)==0xe000)flags|=HOTKEYF_EXT;
    return MAKEWORD(key,flags);
}
static int hotkeyModifiers(WORD value){
    auto flags=HIBYTE(value);return (flags&HOTKEYF_CONTROL?MOD_CONTROL:0)|(flags&HOTKEYF_ALT?MOD_ALT:0)|(flags&HOTKEYF_SHIFT?MOD_SHIFT:0);
}
static S hotkeyName(int key,int mods){
    S name;if(mods&MOD_CONTROL)name+=L"Ctrl + ";if(mods&MOD_ALT)name+=L"Alt + ";if(mods&MOD_SHIFT)name+=L"Shift + ";
    if(!key)return name;
    UINT scan=MapVirtualKeyW(key,MAPVK_VK_TO_VSC_EX);LONG bits=(scan&0xff)<<16;if(scan&0xff00)bits|=1<<24;wchar_t label[80]{};
    if(GetKeyNameTextW(bits,label,80))name+=label;else name+=L"键 "+std::to_wstring(key);return name;
}
static S changeBossRegistration(bool enable,int key,int mods,const Settings* settings=nullptr){
    if(enable&&!validBossKey(key,mods))return L"请选择含 Ctrl 或 Alt 的组合键，或按 F1 至 F11。";
    // Hold the original registration until both the replacement and settings are ready.
    bool replacement=enable&&(!bossRegistered||registeredKey!=key||registeredMods!=mods);
    int next=bossRegistration==3010?3011:3010;
    if(replacement&&!RegisterHotKey(mainWindow,next,mods|MOD_NOREPEAT,key))
        return L"快捷键已被其他程序占用或被系统保留。原快捷键继续有效。";
    if(settings&&!saveSettings(configPath,*settings)){
        if(replacement)UnregisterHotKey(mainWindow,next);
        return L"老板键保存失败。原设置继续有效。";
    }
    if(bossRegistered&&(!enable||replacement))UnregisterHotKey(mainWindow,bossRegistration);
    if(replacement){bossRegistration=next;registeredKey=key;registeredMods=mods;}
    bossRegistered=enable;
    return {};
}
static bool registerBoss(bool enable,int key,int mods,bool notify=true){
    auto error=changeBossRegistration(enable,key,mods);
    if(!error.empty()&&notify)status(error);
    return error.empty();
}
static S applyBossKey(Settings candidate,bool enable,WORD chosen){
    candidate.bossEnabled=enable;
    if(enable){candidate.bossKey=LOBYTE(chosen);candidate.bossMods=hotkeyModifiers(chosen);}
    auto error=changeBossRegistration(enable,candidate.bossKey,candidate.bossMods,&candidate);
    if(!error.empty())return error;
    cfg=candidate;SendMessageW(controls[BossEnabled],BM_SETCHECK,cfg.bossEnabled?BST_CHECKED:BST_UNCHECKED,0);
    SendMessageW(controls[BossKey],HKM_SETHOTKEY,hotkeyControlValue(cfg.bossKey,cfg.bossMods),0);
    set(QuickKey,cfg.bossEnabled?L"老板键  "+hotkeyName(cfg.bossKey,cfg.bossMods):L"老板键已停用");
    status(cfg.bossEnabled?L"老板键已保存："+hotkeyName(cfg.bossKey,cfg.bossMods)+L" · 按一次隐藏，再按恢复。":L"老板键已停用；已隐藏的窗口仍可点击“显示”恢复。");
    return {};
}
static void saveBossKey(bool disable=false){
    Settings candidate;if(!collect(candidate))return;
    WORD chosen=(WORD)SendMessageW(controls[BossKey],HKM_GETHOTKEY,0,0);
    auto error=applyBossKey(candidate,!disable&&SendMessageW(controls[BossEnabled],BM_GETCHECK,0,0)==BST_CHECKED,chosen);
    if(!error.empty())status(error);
}
static void bossFinishTick(){
    bool settled=true;
    for(auto it=bossHidden.begin();it!=bossHidden.end();){
        if(!valid(it->second)){it=bossHidden.erase(it);continue;}
        bool visible=IsWindowVisible(it->first)!=0;
        if(!bossActive&&visible){hidden.erase(it->first);hiddenCompanions.erase(it->first);it=bossHidden.erase(it);continue;}
        if(bossActive?visible:!visible)settled=false;
        ++it;
    }
    if(!settled&&++bossTicks<10)return;
    KillTimer(mainWindow,5);bossBusy=false;
    if(!bossActive&&!bossHidden.empty())bossActive=true;
    saveHidden();refresh();
    if(!settled){if(bossPanelVisible){if(slintHost)slintShowPanel();else{ShowWindow(mainWindow,SW_RESTORE);SetForegroundWindow(mainWindow);}}status(L"部分窗口没有响应老板键；可重试，若游戏以管理员运行，请点击右下角的权限盾牌。");}
}
static void toggleBossRows(const std::vector<Target>& rows){
    if(bossBusy)return;stopArrangement();
    if(bossActive){
        for(auto& [hwnd,t]:bossHidden)if(valid(t))ShowWindowAsync(hwnd,SW_SHOWNA);
        bossActive=false;if(bossPanelVisible){if(slintHost)slintShowPanel();else{ShowWindow(mainWindow,SW_RESTORE);SetForegroundWindow(mainWindow);}}status(L"老板键 · 已发送恢复请求。");
    }else{
        std::map<HWND,Target> batch,overlays;for(auto& t:rows)if(valid(t)&&IsWindowVisible(t.hwnd)){batch[t.hwnd]=t;for(auto& extra:companions(t))overlays[extra.hwnd]=extra;}
        if(batch.empty()){status(L"老板键：没有选中的可见游戏窗口。");return;}
        auto previous=hidden;auto previousCompanions=hiddenCompanions;for(auto& [hwnd,t]:batch)hidden[hwnd]=t;for(auto& [hwnd,t]:overlays)hiddenCompanions[hwnd]=t;
        if(!saveHidden()){hidden=previous;hiddenCompanions=previousCompanions;status(L"无法保存恢复记录，已取消老板键隐藏。");return;}
        bossHidden.clear();for(auto& [hwnd,t]:overlays)if(ShowWindowAsync(hwnd,SW_HIDE))bossHidden[hwnd]=t;for(auto& [hwnd,t]:batch){if(ShowWindowAsync(hwnd,SW_HIDE))bossHidden[hwnd]=t;else if(!previous.count(hwnd))hidden.erase(hwnd);}
        if(bossHidden.empty()){saveHidden();status(L"窗口隐藏失败，请检查管理员权限。");return;}
        bossActive=true;bossPanelVisible=slintHost?slintPanelVisible:IsWindowVisible(mainWindow)!=0&&!IsIconic(mainWindow);
        if(bossPanelVisible){if(slintHost)slintHidePanel();else ShowWindow(mainWindow,trayReady?SW_HIDE:SW_MINIMIZE);}
        status(L"老板键 · 已发送隐藏请求，再按恢复。");
    }
    bossBusy=true;bossTicks=0;SetTimer(mainWindow,5,150,nullptr);
}
static void toggleBoss(){if(bossActive)toggleBossRows({});else{refresh();toggleBossRows(selected());}}
static bool isElevated(){
    HANDLE token{};if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return false;
    TOKEN_ELEVATION info{};DWORD bytes{};bool result=GetTokenInformation(token,TokenElevation,&info,sizeof(info),&bytes)&&info.TokenIsElevated;CloseHandle(token);return result;
}
static S adminHint(bool admin){return admin?L"已以系统管理员身份运行":L"普通权限 · 建议以系统管理员身份运行";}
static bool confirmAdminRestart(){
    if(elevated){status(L"当前已以系统管理员身份运行。");return false;}
    return promptBox(dialogOwner(),
        L"是否以管理员身份重新启动鼠卫兵？\n\n确认后将保存当前设置，并向 Windows 请求管理员权限。如果取消，当前面板会继续运行。",
        L"鼠卫兵 · 管理员启动",MB_YESNO|MB_DEFBUTTON2)==IDYES;
}
static void restartAdmin(){
    if(elevated){status(L"当前已以系统管理员身份运行。");return;}
    Settings next;if(!collect(next))return;
    if(!saveSettings(configPath,next)){status(L"设置保存失败，请稍后重试管理员启动。");return;}cfg=next;
    wchar_t executable[32768]{};if(!GetModuleFileNameW(nullptr,executable,32768))return;
    S parameters=L"--wait-parent "+std::to_wstring(GetCurrentProcessId()),directory=folderOf(executable);
    SHELLEXECUTEINFOW request{sizeof(request)};request.fMask=SEE_MASK_NOCLOSEPROCESS;request.hwnd=dialogOwner();request.lpVerb=L"runas";request.lpFile=executable;request.lpParameters=parameters.c_str();request.lpDirectory=directory.c_str();request.nShow=SW_SHOWNORMAL;
    if(!ShellExecuteExW(&request)){DWORD error=GetLastError();status(error==ERROR_CANCELLED?L"已取消管理员启动，当前程序继续运行。":L"管理员启动失败。"+winError(error));return;}
    if(request.hProcess)CloseHandle(request.hProcess);SendMessageW(mainWindow,WM_CLOSE,0,0);
}
static bool resolveLaunch(const S& path,const S& args,LaunchSpec& output,S& error){
    if(path.empty()){error=L"尚未设置游戏路径，请点“查找”自动读取或扫描安装文件夹。";return false;}
    DWORD attributes=GetFileAttributesW(path.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES){DWORD e=GetLastError();error=e==ERROR_ACCESS_DENIED?L"无法读取游戏路径：权限不足。请检查目录访问权限，或点击右下角的权限盾牌。":L"游戏路径不存在或已移动，请点“查找”重新定位安装目录。";return false;}
    if(attributes&FILE_ATTRIBUTE_DIRECTORY){error=L"这里需要 .exe 文件，请点“查找 → 扫描所选文件夹”选择该安装目录。";return false;}
    if(path.size()<4||lower(path).substr(path.size()-4)!=L".exe"){error=L"所选文件不是 .exe，请选择安装目录的 Launch.exe 或 bin\\onmyoji.exe。";return false;}
    LaunchSpec candidate{path,args,folderOf(path),false};S name=lower(path.substr(path.find_last_of(L"\\/")+1));
    if(name==L"launch.exe"||name==L"yyslauncher.exe"){
        S client=candidate.directory+L"\\bin\\onmyoji.exe";
        if(!fileExists(client)){error=L"该目录缺少 bin\\onmyoji.exe，不能用此启动器追加多开。请通过“查找”选择阴阳师-MuMu模拟器专版，或先用官方启动器完成安装更新。";return false;}
        candidate.executable=client;candidate.directClient=true;
    }else if(name==L"onmyoji.exe"){
        if(lower(candidate.directory.substr(candidate.directory.find_last_of(L"\\/")+1))==L"bin")candidate.directory=folderOf(candidate.directory);
        candidate.directClient=true;
    }
    output=candidate;return true;
}
static bool spawnClient(const LaunchSpec& spec,bool sharp,PROCESS_INFORMATION& process){
    S command=L"\""+spec.executable+L"\""+(spec.args.empty()?L"":L" "+spec.args);std::vector<wchar_t> buffer(command.begin(),command.end());buffer.push_back(0);
    STARTUPINFOW startup{};startup.cb=sizeof(startup);auto environment=launchEnvironment(sharp);
    if(environment.empty()){SetLastError(ERROR_ENVVAR_NOT_FOUND);return false;}
    return CreateProcessW(spec.executable.c_str(),buffer.data(),nullptr,nullptr,FALSE,CREATE_UNICODE_ENVIRONMENT,environment.data(),spec.directory.empty()?nullptr:spec.directory.c_str(),&startup,&process)!=0;
}
static void launchOne(){
    if(launchRemaining<=0)return;
    PROCESS_INFORMATION pi{};
    // A private child environment avoids persistent registry or global environment changes.
    if(!spawnClient(launchSpec,true,pi)){
        DWORD e=GetLastError();stopStartup();status(L"启动失败。"+winError(e)+(e==ERROR_ELEVATION_REQUIRED?L"请点击右下角的权限盾牌，或手动打开客户端。":e==ERROR_BAD_EXE_FORMAT?L"客户端文件无效或不兼容，请通过官方启动器修复安装。":(e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND)?L"客户端文件已移动，请点“查找”重新定位。":L""));return;
    }
    FILETIME born{},exit{},kernel{},user{};uint64_t birth=0;if(GetProcessTimes(pi.hProcess,&born,&exit,&kernel,&user))memcpy(&birth,&born,8);
    startupWindows.push_back({pi.dwProcessId,birth});CloseHandle(pi.hThread);CloseHandle(pi.hProcess);launchRemaining--;status(S(fillingStartup?L"周三更新后补齐 · ":L"")+L"已启动 "+std::to_wstring(launchTotal-launchRemaining)+L" / "+std::to_wstring(launchTotal)+L"，等待窗口就绪…");
    if(slintHost)slintLaunchState();
    if(launchRemaining==0){KillTimer(mainWindow,1);SetTimer(mainWindow,3,1500,nullptr);}
}
static bool observeStartup(StartupWindow& row,const Target& t,ULONGLONG now){
    RECT c{};if(!valid(t)||t.pid!=row.pid||t.born!=row.born||!IsWindowVisible(t.hwnd)||(GetWindowLongPtrW(t.hwnd,GWL_EXSTYLE)&WS_EX_TOOLWINDOW)||GetWindow(t.hwnd,GW_OWNER)||!GetClientRect(t.hwnd,&c)||c.right<320||c.bottom<180)return false;
    if(row.hwnd!=t.hwnd||row.width!=c.right||row.height!=c.bottom||now-row.lastSeen>750){row.hwnd=t.hwnd;row.width=c.right;row.height=c.bottom;row.stableSince=now;}row.lastSeen=now;
    return now-row.stableSince>=1000;
}
struct StartupScan {ULONGLONG now;std::set<DWORD> ready;};
static BOOL CALLBACK scanStartup(HWND w,LPARAM context){auto scan=(StartupScan*)context;DWORD pid=0;GetWindowThreadProcessId(w,&pid);for(auto& row:startupWindows)if(row.pid==pid&&observeStartup(row,targetOf(w),scan->now))scan->ready.insert(pid);return TRUE;}
static bool restorePositions(bool automatic);
static void startupTick(){
    if(startupWindows.empty()){KillTimer(mainWindow,6);return;}ULONGLONG now=GetTickCount64();
    StartupScan scan{now,{}};EnumWindows(scanStartup,(LPARAM)&scan);
    if(now>startupDeadline){S missing;for(auto& row:startupWindows)if(!scan.ready.count(row.pid)){if(!missing.empty())missing+=L"、";missing+=std::to_wstring(row.pid);}stopStartup();refresh();status(L"等待超时 · 未就绪 PID："+missing+L"；检查客户端后刷新并手动排列，已启动窗口继续运行。");return;}
    if(launchRemaining||scan.ready.size()!=startupWindows.size()){
        S progress=S(fillingStartup?L"周三更新后补齐 · ":L"")+L"已启动 "+std::to_wstring(launchTotal-launchRemaining)
            +L"/"+std::to_wstring(launchTotal)+L" · 窗口就绪 "+std::to_wstring(scan.ready.size())
            +L"/"+std::to_wstring(launchTotal)+L" · 剩余 "+std::to_wstring((startupDeadline-now+999)/1000)+L" 秒（Esc 取消等待）";
        // Keep the 250 ms readiness checks without repainting the same countdown.
        if(progress!=text(statusWindow))status(progress);
        return;
    }
    for(auto& row:startupWindows){auto t=targetOf(row.hwnd);if(valid(t)&&t.pid==row.pid&&t.born==row.born)manualTargets.push_back(t);}
    if(fillingStartup){cfg.wednesdayFillDay=0;persist();}stopStartup();refresh();status(L"游戏窗口已就绪，正在应用尺寸并排列…");if(!cfg.restoreLayout||!restorePositions(true))operate(Arrange);
}
static void beginLaunch(const S& internalTestArgs=L"",int mode=-1){
    if(launchRemaining>0||!startupWindows.empty()||!closingWindows.empty())return;Settings c;if(!collect(c))return;LaunchSpec next;S error;
    if(!resolveLaunch(c.path,internalTestArgs,next,error)){status(error);return;}
    SYSTEMTIME now{};GetLocalTime(&now);refresh();std::set<std::pair<DWORD,uint64_t>> live;for(auto& row:targets)if(valid(row))live.insert({row.pid,row.born});
    if(!testMode&&reminderDue(c,now,(int)live.size())){
        c.wednesdayReminder=reminderDay(now);cfg=c;if(!saveSettings(configPath,cfg)){status(L"无法保存本周提醒记录，请检查配置目录权限后重试。");return;}
        S content=L"阴阳师通常在周三更新。建议先只保留一个客户端完成更新，再启动其他客户端。\n本提示每周三 9 点后仅显示一次，并不代表已检测到官方更新。";
        if(!live.empty())content+=L"\n\n当前已打开 "+std::to_wstring(live.size())+L" 个客户端；选择第一项将保留第一个，正常关闭其余客户端并自动确认退出，未保存进度可能丢失。";
        TASKDIALOG_BUTTON buttons[]={{101,L"先只保留一个客户端用于更新"},{102,L"已完成更新，继续多开"}};TASKDIALOGCONFIG dialog{};dialog.cbSize=sizeof(dialog);dialog.hwndParent=dialogOwner();dialog.dwFlags=TDF_ALLOW_DIALOG_CANCELLATION|TDF_POSITION_RELATIVE_TO_WINDOW;dialog.pszWindowTitle=L"鼠卫兵 · 周三更新提醒";dialog.pszMainInstruction=L"先用一个客户端完成游戏更新？";dialog.pszContent=content.c_str();dialog.cButtons=2;dialog.pButtons=buttons;dialog.nDefaultButton=101;int choice=IDCANCEL;
        if(FAILED(showPrompt(&dialog,&choice,nullptr,nullptr))||choice==IDCANCEL)return;
        if(choice==101){
            c.wednesdayFillDay=reminderDay(now);cfg=c;if(!saveSettings(configPath,cfg)){status(L"无法保存补齐状态，请检查配置目录权限后重试。");return;}
            stopArrangement();if(!live.empty()){auto extras=extraClients(targets);if(!extras.empty())beginClose(extras);else status(L"保留当前客户端用于更新；完成后再点击多开将补齐设定数量。");return;}
            // Updating is a deliberate single-launch flow; normal multi-launch
            // continues to use the independent bin/onmyoji.exe entry point.
            S launcher;for(auto name:{L"Launch.exe",L"YysLauncher.exe"}){S path=next.directory+L"\\"+name;if(fileExists(path)){launcher=path;break;}}
            if(launcher.empty()){status(L"未找到官方启动器，请选择 Launch.exe 或先手动完成游戏更新。");return;}
            LaunchSpec update{launcher,L"",next.directory,false};PROCESS_INFORMATION process{};if(!spawnClient(update,true,process)){status(L"单客户端更新启动失败。"+winError(GetLastError()));return;}CloseHandle(process.hThread);CloseHandle(process.hProcess);status(L"已打开一次官方启动器；更新完成后再点击多开将补齐设定数量。");return;
        }
    }
    Settings plan=c;if(mode>=0)plan.fill=mode==1;
    int count=launchCount(plan,now,(int)live.size());bool fill=fillDue(c,now);
    if(count==0){c.wednesdayFillDay=0;cfg=c;persist();status(S(fill?L"周三更新后补齐 · ":L"")+L"当前已有 "+std::to_wstring(live.size())+L" 个，已达到设定数量，无需启动。");return;}
    stopArrangement();cfg=c;persist();fillingStartup=fill;launchSpec=next;startupWindows.clear();startupDeadline=GetTickCount64()+120000;launchRemaining=launchTotal=count;EnableWindow(controls[Launch],FALSE);SetTimer(mainWindow,1,c.delay,nullptr);SetTimer(mainWindow,6,250,nullptr);launchOne();
}
static void browse(){wchar_t path[32768]{};OPENFILENAMEW o{};o.lStructSize=sizeof(o);o.hwndOwner=dialogOwner();o.lpstrFilter=L"游戏或启动器 (*.exe)\0*.exe\0\0";o.lpstrFile=path;o.nMaxFile=32768;o.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;if(GetOpenFileNameW(&o)){set(Path,path);persist();}}
static const wchar_t* OfficialDownload=L"https://yys.163.com/zmb/";
static void addGamePath(std::vector<S>& paths,const S& path){
    if(paths.size()>=32||!fileExists(path))return;
    for(auto& previous:paths)if(lower(previous)==lower(path))return;paths.push_back(path);
}
static void launchersIn(std::vector<S>& paths,S folder){
    while(!folder.empty()&&(folder.back()==L'\\'||folder.back()==L'/'))folder.pop_back();
    for(auto exe:{L"\\launch.exe",L"\\YysLauncher.exe"})addGamePath(paths,folder+exe);
    if(lower(folder.substr(folder.find_last_of(L"\\/")+1))==L"bin")for(auto exe:{L"\\launch.exe",L"\\YysLauncher.exe"})addGamePath(paths,folderOf(folder)+exe);
}
struct RunningDiscovery {std::vector<S> paths;std::set<DWORD> checked;};
static BOOL CALLBACK discoverRunning(HWND window,LPARAM data){
    if(!GetWindowTextLengthW(window))return TRUE;auto& found=*(RunningDiscovery*)data;DWORD pid{};GetWindowThreadProcessId(window,&pid);if(!found.checked.insert(pid).second)return TRUE;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!process)return TRUE;
    wchar_t path[32768]{};DWORD n=32768;if(QueryFullProcessImageNameW(process,0,path,&n)){
        S image(path,n),name=lower(image.substr(image.find_last_of(L"\\/")+1));
        if(name==L"onmyoji.exe"||name==L"yyslauncher.exe")launchersIn(found.paths,folderOf(image));
    }CloseHandle(process);return TRUE;
}
static std::vector<S> gameCandidates(){
    RunningDiscovery running;EnumWindows(discoverRunning,(LPARAM)&running);auto paths=running.paths;
    addGamePath(paths,cfg.path);addGamePath(paths,L"K:\\Netease\\yys\\launch.exe");
    for(auto root:{HKEY_LOCAL_MACHINE,HKEY_CURRENT_USER})for(auto view:{KEY_WOW64_32KEY,KEY_WOW64_64KEY}){
        HKEY h;if(RegOpenKeyExW(root,L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall",0,KEY_READ|view,&h)!=ERROR_SUCCESS)continue;
        for(DWORD i=0;;i++){wchar_t name[512];DWORD n=512;if(RegEnumKeyExW(h,i,name,&n,nullptr,nullptr,nullptr,nullptr)!=ERROR_SUCCESS)break;HKEY sub;
            if(RegOpenKeyExW(h,name,0,KEY_READ|view,&sub)!=ERROR_SUCCESS)continue;
            wchar_t display[2048]{},location[32768]{};DWORD bytes=sizeof(display);RegQueryValueExW(sub,L"DisplayName",nullptr,nullptr,(BYTE*)display,&bytes);
            if(S(display).find(L"阴阳师")!=S::npos){bytes=sizeof(location);if(RegQueryValueExW(sub,L"InstallLocation",nullptr,nullptr,(BYTE*)location,&bytes)==ERROR_SUCCESS)launchersIn(paths,location);}
            RegCloseKey(sub);
        }RegCloseKey(h);
    }
    wchar_t drives[512]{};GetLogicalDriveStringsW(512,drives);
    for(auto drive=drives;*drive;drive+=wcslen(drive)+1)if(GetDriveTypeW(drive)==DRIVE_FIXED){
        for(auto relative:{L"Netease\\yys",L"NetEase\\Onmyoji",L"Onmyoji",L"Games\\yys",L"Games\\Onmyoji",L"Program Files\\Netease\\yys",L"Program Files (x86)\\Netease\\yys"})launchersIn(paths,S(drive)+relative);
    }
    return paths;
}
static S detectGame(){auto paths=gameCandidates();return paths.empty()?L"":paths.front();}
struct ScanResult {std::vector<S> paths;bool limited=false;};
static ScanResult* pendingScan=nullptr;
static ScanResult scanGameFolder(const S& root){
    ScanResult result;std::vector<std::pair<S,int>> folders{{root,0}};ULONGLONG deadline=GetTickCount64()+3000;int entries=0;
    for(size_t at=0;at<folders.size();at++){
        if(GetTickCount64()>=deadline||entries>=6000){result.limited=true;break;}
        auto folder=folders[at].first;int depth=folders[at].second;launchersIn(result.paths,folder);if(depth>=3)continue;
        WIN32_FIND_DATAW item{};HANDLE search=FindFirstFileW((folder+L"\\*").c_str(),&item);if(search==INVALID_HANDLE_VALUE)continue;
        do{
            if(++entries>=6000||GetTickCount64()>=deadline){result.limited=true;break;}
            if((item.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&!(item.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)&&S(item.cFileName)!=L"."&&S(item.cFileName)!=L".."){
                if(folders.size()<256)folders.push_back({folder+L"\\"+item.cFileName,depth+1});else result.limited=true;
            }
        }while(FindNextFileW(search,&item));FindClose(search);
    }return result;
}
static void selectDiscovered(const ScanResult& result){
    if(result.paths.empty()){status(result.limited?L"扫描已达到范围限制；请选择更接近安装位置的文件夹。":L"未找到客户端；可通过“查找 → 官方下载”安装阴阳师-MuMu模拟器专版。");return;}
    int index=0;
    if(result.paths.size()>1&&slintHost){
        std::vector<TASKDIALOG_BUTTON> options;
        for(size_t i=0;i<result.paths.size();i++)options.push_back({4100+(int)i,result.paths[i].c_str()});
        TASKDIALOGCONFIG dialog{sizeof(dialog)};
        dialog.hwndParent=dialogOwner();
        dialog.dwFlags=TDF_POSITION_RELATIVE_TO_WINDOW;
        dialog.pszWindowTitle=L"鼠卫兵 · 扫描结果";
        dialog.pszMainInstruction=L"选择游戏启动路径";
        dialog.dwCommonButtons=TDCBF_OK_BUTTON|TDCBF_CANCEL_BUTTON;
        dialog.cRadioButtons=(UINT)options.size();dialog.pRadioButtons=options.data();dialog.nDefaultRadioButton=4100;
        int choice=0, radio=0;
        if(FAILED(showPrompt(&dialog,&choice,&radio,nullptr))||choice!=IDOK||radio<4100||radio>=4100+(int)options.size())return;
        index=radio-4100;
    }else if(result.paths.size()>1){
        HMENU menu=CreatePopupMenu();for(size_t i=0;i<result.paths.size();i++){S name=result.paths[i];for(size_t p=0;(p=name.find(L'&',p))!=S::npos;p+=2)name.insert(p,L"&");AppendMenuW(menu,MF_STRING,4100+(UINT)i,name.c_str());}
        RECT rect{};GetWindowRect(controls[AutoFind],&rect);int command=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,rect.left,rect.bottom,0,mainWindow,nullptr);DestroyMenu(menu);
        if(command<4100||command>=4100+(int)result.paths.size())return;index=command-4100;
    }
    set(Path,result.paths[index]);persist();if(slintHost)slintSettings();status(L"已读取客户端路径："+result.paths[index]+(result.limited?L"（扫描范围有限）":L""));
}
struct ScanRequest {S root;HWND panel;};
static DWORD WINAPI scanWorker(void* data){
    auto request=(ScanRequest*)data;auto result=new ScanResult(scanGameFolder(request->root));HWND panel=request->panel;delete request;
    if(!PostMessageW(panel,WM_APP+2,0,(LPARAM)result))delete result;return 0;
}
static void browseGameFolder(){
    IFileDialog* dialog{};if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog)))){status(L"无法打开文件夹选择，请使用“选择”指定启动器。");return;}
    DWORD options{};dialog->GetOptions(&options);dialog->SetOptions(options|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST);dialog->SetTitle(L"选择阴阳师安装文件夹（扫描至三层子目录）");
    S root;if(SUCCEEDED(dialog->Show(dialogOwner()))){IShellItem* item{};if(SUCCEEDED(dialog->GetResult(&item))){PWSTR path{};if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))){root=path;CoTaskMemFree(path);}item->Release();}}dialog->Release();if(root.empty())return;
    auto request=new ScanRequest{root,mainWindow};HANDLE worker=CreateThread(nullptr,0,scanWorker,request,0,nullptr);if(!worker){delete request;status(L"扫描无法启动，请重试。");return;}CloseHandle(worker);EnableWindow(controls[AutoFind],FALSE);status(L"正在扫描所选文件夹…");
}
static void discoveryMenu(){
    HMENU menu=CreatePopupMenu();AppendMenuW(menu,MF_STRING,4001,L"自动读取：运行中的客户端 / 安装记录 / 常见目录");AppendMenuW(menu,MF_STRING,4002,L"扫描所选文件夹…");AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,4003,L"官方下载 · 阴阳师-MuMu模拟器专版");
    RECT rect{};GetWindowRect(controls[AutoFind],&rect);int command=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,rect.left,rect.bottom,0,mainWindow,nullptr);DestroyMenu(menu);
    if(command==4001)selectDiscovered({gameCandidates(),false});else if(command==4002)browseGameFolder();else if(command==4003){
        auto result=(INT_PTR)ShellExecuteW(mainWindow,L"open",OfficialDownload,nullptr,nullptr,SW_SHOWNORMAL);status(result>32?L"已打开官方下载页面，请选择阴阳师-MuMu模拟器专版；安装后再自动查找。":L"无法打开浏览器，请访问 https://yys.163.com/zmb/ 。");
    }
}
static void firstUse(){
    if(cfg.setupComplete)return;
    TASKDIALOG_BUTTON buttons[]={{101,L"查找游戏目录"},{102,L"稍后手动设置"}};
    TASKDIALOGCONFIG dialog{};dialog.cbSize=sizeof(dialog);dialog.hwndParent=mainWindow;dialog.dwFlags=TDF_ALLOW_DIALOG_CANCELLATION|TDF_POSITION_RELATIVE_TO_WINDOW;dialog.pszWindowTitle=L"鼠卫兵 · 首次使用";dialog.pszMainInstruction=L"先找到客户端，再确认尺寸和数量";dialog.pszContent=L"自动查找优先读取运行中的客户端，其次检查安装记录和常见目录。\n未找到时，可通过主面板“查找”扫描安装文件夹或打开官方下载页面。\n此过程不会启动或修改游戏窗口。";dialog.cButtons=2;dialog.pButtons=buttons;dialog.nDefaultButton=101;int choice=0;
    if(FAILED(showPrompt(&dialog,&choice,nullptr,nullptr)))return;
    if(choice==101)selectDiscovered({gameCandidates(),false});
    cfg.setupComplete=true;persist();
    if(choice!=101){status(L"可随时点击“查找”定位游戏目录，再确认尺寸和启动数量。");return;}
    if(choice==101){LaunchSpec plan;S error;if(!resolveLaunch(value(Path),L"",plan,error)){status(error);SetFocus(controls[Path]);return;}}
    S content=L"当前尺寸："+value(Width)+L" × "+value(Height)+L"（默认锁定 16:9，可取消）\n每次启动数量："+value(Count)+L"\n\n可直接在主面板修改；准备好后自行点击“启动 / 多开”。";
    promptBox(mainWindow,content.c_str(),L"鼠卫兵 · 确认初始设置",MB_OK|MB_ICONINFORMATION);SetFocus(controls[Width]);status(L"请确认尺寸和数量，再点击启动；“查找”可重新定位游戏目录。");
}
static HWND control(int id,const wchar_t* cls,const S& label,DWORD style,DWORD ex=0){
    HWND w=CreateWindowExW(ex,cls,label.c_str(),WS_CHILD|WS_VISIBLE|style,0,0,1,1,mainWindow,(HMENU)(INT_PTR)id,instance,nullptr);controls[id]=w;SendMessageW(w,WM_SETFONT,(WPARAM)bodyFont,TRUE);return w;
}
static void label(int id,const S& s){if(slintHost)return;control(id,L"STATIC",s,SS_LEFT);}
static LRESULT CALLBACK editFocus(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR){
    if(msg==WM_SETFOCUS||msg==WM_KILLFOCUS)InvalidateRect(GetParent(w),nullptr,FALSE);
    return DefSubclassProc(w,msg,wp,lp);
}
static void edit(int id,const S& s,bool numeric=false){
    auto w=control(id,L"EDIT",s,WS_TABSTOP|ES_AUTOHSCROLL|(numeric?ES_NUMBER:0));
    SendMessageW(w,EM_SETLIMITTEXT,numeric?8:(id==Filter?256:32000),0);
    SetWindowSubclass(w,editFocus,1,0);
}
static LRESULT CALLBACK buttonProc(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR){
    if(msg==WM_MOUSEMOVE&&!hover[w]){hover[w]=true;TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,w,0};TrackMouseEvent(&t);InvalidateRect(w,nullptr,TRUE);}
    if(msg==WM_MOUSELEAVE){hover[w]=false;InvalidateRect(w,nullptr,TRUE);}
    return DefSubclassProc(w,msg,wp,lp);
}
static void button(int id,const S& s){if(slintHost)return;auto w=control(id,L"BUTTON",s,WS_TABSTOP|BS_OWNERDRAW);SetWindowSubclass(w,buttonProc,1,0);}
static void drawButton(DRAWITEMSTRUCT* d){
    bool primary=d->CtlID==Launch,disabled=(d->itemState&ODS_DISABLED)!=0;
    COLORREF fill=primary?RGB(40,126,120):RGB(248,250,252),ink=primary?RGB(255,255,255):RGB(45,59,72);
    if(d->CtlID==Arrange)ink=RGB(40,126,120);
    if(d->CtlID==CloseAll){fill=RGB(255,255,255);ink=RGB(163,76,86);}
    if(disabled){fill=RGB(235,237,240);ink=RGB(153,158,168);}else if(hover[d->hwndItem]||(d->itemState&ODS_SELECTED)){fill=RGB(std::max(0,(int)GetRValue(fill)-9),std::max(0,(int)GetGValue(fill)-9),std::max(0,(int)GetBValue(fill)-9));}
    bool header=d->CtlID==Background||d->CtlID==Help;
    FillRect(d->hDC,&d->rcItem,header?background:cardBrush);
    ui::rounded(d->hDC,d->rcItem,fill,primary||d->CtlID==CloseAll?fill:d->CtlID==Arrange&&!disabled?ui::Accent:ui::Line,px(6));
    static const std::map<UINT,ui::Symbol> icons={{Launch,ui::Play},{Arrange,ui::Arrange},{Refresh,ui::Refresh},{Mute,ui::Sound},{Hide,ui::Hide},{Show,ui::Show},{Help,ui::Book},{Background,ui::Monitor},{Admin,ui::Shield}};
    SetBkMode(d->hDC,TRANSPARENT);SetTextColor(d->hDC,ink);
    auto oldFont=SelectObject(d->hDC,primary?sectionFont:bodyFont);S caption=text(d->hwndItem);RECT r=d->rcItem;
    if(auto icon=icons.find(d->CtlID);icon!=icons.end()){
        SIZE size{};GetTextExtentPoint32W(d->hDC,caption.c_str(),(int)caption.size(),&size);
        int x=(r.left+r.right-size.cx-px(22))/2,y=(r.top+r.bottom-px(16))/2;
        ui::symbol(d->hDC,{x,y,x+px(16),y+px(16)},icon->second,ink);
        r.left=x+px(22);
        DrawTextW(d->hDC,caption.c_str(),-1,&r,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    }else DrawTextW(d->hDC,caption.c_str(),-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    if(d->itemState&ODS_FOCUS){InflateRect(&r,-px(4),-px(4));DrawFocusRect(d->hDC,&r);}SelectObject(d->hDC,oldFont);
}
static void fonts(){
    if(bodyFont)DeleteObject(bodyFont);if(titleFont)DeleteObject(titleFont);if(sectionFont)DeleteObject(sectionFont);
    bodyFont=CreateFontW(-px(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
    titleFont=CreateFontW(-px(23),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
    sectionFont=CreateFontW(-px(15),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
    for(auto& [id,w]:controls)SendMessageW(w,WM_SETFONT,(WPARAM)(id==Header?titleFont:id==LLaunch||id==LWindows?sectionFont:bodyFont),TRUE);if(statusWindow)SendMessageW(statusWindow,WM_SETFONT,(WPARAM)bodyFont,TRUE);
}
static bool compactDetailsFooter(int height){return detailsOpen&&height<px(744);}
static void layout(){
    RECT r;GetClientRect(mainWindow,&r);int W=MulDiv(r.right,96,dpi),H=MulDiv(r.bottom,96,dpi);int space=W-48;
    bool compactFooter=compactDetailsFooter(r.bottom);
    auto place=[&](int id,int x,int y,int w,int h){MoveWindow(controls[id],px(x),px(y),px(w),px(h),TRUE);};
    auto field=[&](int id,int x,int y,int w){place(id,x+6,y+5,w-12,20);};
    place(Icon,22,10,48,48);place(Header,81,8,170,30);place(Subtitle,82,40,170,20);place(About,256,40,76,22);place(Background,W-180,20,72,32);place(Help,W-100,20,76,32);
    place(LLaunch,53,88,120,22);place(PathState,W-222,88,194,22);ShowWindow(controls[LPath],SW_HIDE);
    field(Path,52,120,W-244);place(AutoFind,W-180,120,76,30);place(Browse,W-92,120,64,30);
    place(LCount,28,173,36,20);field(Count,72,168,48);place(LDelay,140,173,70,20);field(Delay,212,168,64);place(CloseAll,W-306,166,88,34);place(Launch,W-210,166,182,34);
    place(LWindows,53,232,80,24);place(ClientBadge,144,232,156,20);place(Refresh,W-102,228,74,30);
    place(LWidth,28,275,24,20);field(Width,60,270,76);place(LHeight,152,275,24,20);field(Height,184,270,76);place(LockRatio,278,273,108,24);place(Resize,W-156,268,128,34);
    place(LScreen,28,317,32,20);place(Screen,72,312,W-322,200);place(Arrange,W-234,310,206,34);
    place(LOpacity,28,359,88,20);field(Opacity,120,354,56);place(Alpha,188,352,64,34);place(Mute,W-350,352,174,34);place(Hide,W-164,352,64,34);place(Show,W-92,352,64,34);
    place(Details,16,408,286,36);place(QuickKey,316,417,W-340,20);
    set(QuickKey,cfg.bossEnabled?L"老板键  "+hotkeyName(cfg.bossKey,cfg.bossMods):L"老板键已停用");LaunchSpec pathCheck;S pathError;set(PathState,resolveLaunch(value(Path),L"",pathCheck,pathError)?L"路径已就绪":L"路径待检查");
    if(!detailsOpen)finishVolumeEdit();
    for(int id:{LFilter,Filter,Pick,SelectAll,SelectNone,List,LBoss,BossEnabled,BossKey,BossSave,BossDisable})ShowWindow(controls[id],detailsOpen?SW_SHOW:SW_HIDE);
    if(detailsOpen){
        place(LFilter,28,465,40,20);field(Filter,76,460,W-414);place(Pick,W-326,460,140,30);place(SelectAll,W-178,460,68,30);place(SelectNone,W-102,460,74,30);
        place(LBoss,28,505,56,20);place(BossEnabled,88,500,64,30);place(BossKey,160,500,W-384,30);place(BossSave,W-212,498,108,34);place(BossDisable,W-92,498,64,34);
        place(List,24,536,space,std::max(0,H-536-(compactFooter?76:120)));
    }
    place(Hint,52,H-(compactFooter?58:92),W-230,20);
    place(Admin,W-170,H-(compactFooter?46:98),146,30);
    MoveWindow(statusWindow,px(52),r.bottom-px(compactFooter?31:49),r.right-px(compactFooter?230:76),px(compactFooter?28:38),TRUE);
    // Native combo boxes choose their own closed height. Align labels using
    // the actual control bounds rather than the requested dropdown height.
    for(auto pair:{std::pair<int,int>{LPath,Path},{LCount,Count},{LDelay,Delay},{LFilter,Filter},{LWidth,Width},{LHeight,Height},{LScreen,Screen},{LOpacity,Opacity},{LBoss,BossEnabled}}){RECT label{},field{};if(!GetWindowRect(controls[pair.first],&label)||!GetWindowRect(controls[pair.second],&field)||field.bottom<=field.top)continue;MapWindowPoints(nullptr,mainWindow,(POINT*)&label,2);MapWindowPoints(nullptr,mainWindow,(POINT*)&field,2);MoveWindow(controls[pair.first],label.left,field.top+(field.bottom-field.top-(label.bottom-label.top))/2,label.right-label.left,label.bottom-label.top,TRUE);}
    if(listWindow){RECT table{};GetClientRect(listWindow,&table);int widths[]={std::max(px(100),(int)table.right-px(416)-GetSystemMetricsForDpi(SM_CXVSCROLL,dpi)-2),px(108),px(60),px(100),px(84),px(64)};for(int i=0;i<6;i++)ListView_SetColumnWidth(listWindow,i,widths[i]);}
}
static void panelSize(){RECT r{0,0,px(640),px(detailsOpen?800:552)},old{};GetWindowRect(mainWindow,&old);DWORD style=(DWORD)GetWindowLongPtrW(mainWindow,GWL_STYLE),ex=(DWORD)GetWindowLongPtrW(mainWindow,GWL_EXSTYLE);using AdjustDpi=BOOL(WINAPI*)(LPRECT,DWORD,BOOL,DWORD,UINT);auto adjust=(AdjustDpi)GetProcAddress(GetModuleHandleW(L"user32.dll"),"AdjustWindowRectExForDpi");if(adjust)adjust(&r,style,FALSE,ex,(UINT)dpi);else AdjustWindowRectEx(&r,style,FALSE,ex);MONITORINFO mi{sizeof(mi)};if(!GetMonitorInfoW(MonitorFromWindow(mainWindow,MONITOR_DEFAULTTONEAREST),&mi))return;int width=std::min(r.right-r.left,mi.rcWork.right-mi.rcWork.left),height=std::min(r.bottom-r.top,mi.rcWork.bottom-mi.rcWork.top);int x=std::clamp((int)old.left,(int)mi.rcWork.left,(int)mi.rcWork.right-width),y=std::clamp((int)old.top,(int)mi.rcWork.top,(int)mi.rcWork.bottom-height);SetWindowPos(mainWindow,nullptr,x,y,width,height,SWP_NOZORDER|SWP_NOACTIVATE);RECT actual{};if(GetWindowRect(mainWindow,&actual)){int moveX=actual.left<mi.rcWork.left?mi.rcWork.left-actual.left:actual.right>mi.rcWork.right?mi.rcWork.right-actual.right:0;int moveY=actual.top<mi.rcWork.top?mi.rcWork.top-actual.top:actual.bottom>mi.rcWork.bottom?mi.rcWork.bottom-actual.bottom:0;if(moveX||moveY)SetWindowPos(mainWindow,nullptr,x+moveX,y+moveY,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);}layout();InvalidateRect(mainWindow,nullptr,TRUE);}
static HWINEVENTHOOK clientEvents;
static bool refreshPending=false;
static void CALLBACK clientChanged(HWINEVENTHOOK,DWORD event,HWND w,LONG object,LONG child,DWORD,DWORD){
    if(!w||object!=OBJID_WINDOW||child!=CHILDID_SELF||(!slintPanelVisible&&!cfg.alerts&&!cfg.smart&&!cfg.snap)||refreshPending)return;
    if(event==EVENT_OBJECT_DESTROY){
        if(std::none_of(targets.begin(),targets.end(),[&](const Target& t){return t.hwnd==w;}))return;
    }else if(GetAncestor(w,GA_ROOT)!=w||GetWindow(w,GW_OWNER))return;
    refreshPending=SetTimer(mainWindow,11,600,nullptr)!=0;
}
static void createUi(){
    sizingFields=true;if(cfg.lockRatio)cfg.height=gameHeight(cfg.width);
    if(!slintHost){fonts();auto icon=control(Icon,L"STATIC",L"",SS_ICON|SS_CENTERIMAGE);SendMessageW(icon,STM_SETICON,(WPARAM)LoadImageW(instance,MAKEINTRESOURCEW(101),IMAGE_ICON,px(42),px(42),LR_DEFAULTCOLOR),0);label(Header,L"鼠卫兵");SendMessageW(controls[Header],WM_SETFONT,(WPARAM)titleFont,TRUE);label(Subtitle,L"阴阳师窗口管家 · "+updates::currentVersion());button(Background,L"后台");button(Details,L"›  窗口选择 / 高级设置");button(Help,L"说明");label(LLaunch,L"游戏启动");control(PathState,L"STATIC",L"",SS_RIGHT);control(QuickKey,L"STATIC",L"",SS_RIGHT);}
    label(LPath,L"游戏");edit(Path,cfg.path);button(AutoFind,L"查找 ▾");button(Browse,L"选择");
    label(LCount,L"数量");edit(Count,std::to_wstring(cfg.count),true);label(LDelay,L"间隔ms");edit(Delay,std::to_wstring(cfg.delay),true);button(Launch,L"启动 / 多开");button(CloseAll,L"批量关闭");if(!slintHost)control(About,WC_LINK,L"<a>关于·更新</a>",WS_TABSTOP);
    label(LFilter,L"进程");edit(Filter,cfg.filter);button(Refresh,L"刷新");button(Pick,L"添加窗口（3 秒）");
    label(LWindows,L"窗口管理");label(ClientBadge,L"");button(SelectAll,L"全选");button(SelectNone,L"全不选");
    listWindow=control(List,WC_LISTVIEWW,L"",WS_TABSTOP|LVS_REPORT|LVS_SHOWSELALWAYS,WS_EX_CLIENTEDGE);
    if(!slintHost)SetWindowTheme(listWindow,L"Explorer",nullptr);
    ListView_SetExtendedListViewStyle(listWindow,LVS_EX_CHECKBOXES|LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER|LVS_EX_LABELTIP);
    const wchar_t* names[]={L"窗口标题",L"进程",L"状态",L"尺寸",L"音量 %",L"操作"};for(int i=0;i<6;i++){LVCOLUMNW c{};c.mask=LVCF_TEXT|LVCF_WIDTH;c.pszText=(LPWSTR)names[i];c.cx=px(120);ListView_InsertColumn(listWindow,i,&c);}
    label(LWidth,L"宽");edit(Width,std::to_wstring(cfg.width),true);label(LHeight,L"高");edit(Height,std::to_wstring(cfg.height),true);control(LockRatio,L"BUTTON",L"锁定 16:9",WS_TABSTOP|BS_AUTOCHECKBOX);SendMessageW(controls[LockRatio],BM_SETCHECK,cfg.lockRatio?BST_CHECKED:BST_UNCHECKED,0);button(Resize,L"应用尺寸");
    label(LScreen,L"屏幕");control(Screen,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL);
    button(Arrange,L"自动排列");label(LOpacity,L"不透明度 %");edit(Opacity,std::to_wstring(cfg.opacity),true);button(Alpha,L"应用");button(Hide,L"隐藏");button(Show,L"显示");
    if(!slintHost){label(LBoss,L"老板键");control(BossEnabled,L"BUTTON",L"启用",WS_TABSTOP|BS_AUTOCHECKBOX);SendMessageW(controls[BossEnabled],BM_SETCHECK,cfg.bossEnabled?BST_CHECKED:BST_UNCHECKED,0);
    control(BossKey,HOTKEY_CLASSW,L"",WS_TABSTOP);SendMessageW(controls[BossKey],HKM_SETHOTKEY,hotkeyControlValue(cfg.bossKey,cfg.bossMods),0);button(BossSave,L"保存快捷键");button(BossDisable,L"停用");
    label(Hint,adminHint(elevated));button(Admin,elevated?L"已是管理员":L"管理员启动");EnableWindow(controls[Admin],!elevated);
    button(Mute,L"静音 / 取消静音");}
    statusWindow=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_LEFT,0,0,0,0,mainWindow,nullptr,instance,nullptr);SendMessageW(statusWindow,WM_SETFONT,(WPARAM)bodyFont,TRUE);
    if(!slintHost)fonts();sizingFields=false;screens();if(!slintHost)layout();refresh();status(L"就绪 · 默认选择全部游戏窗口");
}
static void restoreHidden(){for(auto& [h,t]:hidden)if(valid(t))ShowWindowAsync(h,SW_SHOW);for(auto& [h,t]:hiddenCompanions)if(valid(t))ShowWindowAsync(h,SW_SHOW);}
static bool addTray(){
    if(smokeMode)return false;
    tray.cbSize=sizeof(tray);tray.hWnd=mainWindow;tray.uID=1;tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP|NIF_SHOWTIP;tray.uCallbackMessage=TrayMessage;tray.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));wcscpy_s(tray.szTip,L"鼠卫兵 · 双击打开，右键退出");
    trayReady=Shell_NotifyIconW(NIM_ADD,&tray)!=0;if(trayReady){tray.uVersion=NOTIFYICON_VERSION_4;Shell_NotifyIconW(NIM_SETVERSION,&tray);}return trayReady;
}
static void showUpdate(updates::Result* result){
    if(!result)return;
    if(result->release.version.empty()){delete result;return;}
    S message=L"鼠卫兵 "+updates::currentVersion()+L" → "+result->release.version+L"。\n确认后下载更新，完成时会重启鼠卫兵，游戏继续运行。\n\n"+result->release.body.substr(0,1000);
    TASKDIALOG_BUTTON buttons[]={{101,L"下载并更新"},{102,L"稍后"},{103,L"跳过此版"}};
    TASKDIALOGCONFIG dialog{sizeof(dialog)};dialog.hwndParent=dialogOwner();dialog.pszWindowTitle=L"鼠卫兵 · 软件更新";
    dialog.dwFlags=TDF_ALLOW_DIALOG_CANCELLATION|TDF_POSITION_RELATIVE_TO_WINDOW;
    dialog.pszContent=message.c_str();dialog.cButtons=3;dialog.pButtons=buttons;dialog.nDefaultButton=102;
    int choice=0;showPrompt(&dialog,&choice,nullptr,nullptr);
    if(choice==103)atomicWrite(configDir+L"\\skip-version",result->release.version.data(),result->release.version.size()*2);
    if(choice==101){updateBusy=updates::download(mainWindow,result->release);status(updateBusy?L"正在下载更新，完成后自动重启鼠卫兵…":L"无法开始下载，请稍后重试。");}
    delete result;
}
static void checkUpdates(bool manual){if(updateBusy){if(manual)status(L"正在检查或下载更新，请稍候。");return;}updateBusy=updates::check(mainWindow,manual);if(manual)status(updateBusy?L"正在检查 GitHub Release…":L"无法开始检查更新。");}
static void receiveUpdate(updates::Result* result){
    updateBusy=false;if(!result->error.empty()){if(result->manual)status(result->error);delete result;return;}
    if(result->download){S error;if(updates::handoff(result->file,error)){delete result;SendMessageW(mainWindow,WM_CLOSE,0,0);return;}status(error);delete result;return;}
    if(result->release.version.empty()){if(result->manual)status(L"当前已是最新版本。");delete result;return;}
    std::vector<unsigned char> skip;
    if(!result->manual&&readBytes(configDir+L"\\skip-version",skip)&&skip.size()==result->release.version.size()*2
        &&!memcmp(skip.data(),result->release.version.data(),skip.size())){delete result;return;}
    delete pendingUpdate;pendingUpdate=result;SetWindowTextW(controls[About],L"<a>有更新</a>");
    HWND owner=dialogOwner();
    if(IsWindowVisible(owner)&&IsWindowEnabled(owner)&&!IsIconic(owner)&&(result->manual||(GetForegroundWindow()==owner&&startupWindows.empty()&&arrangement.rows.empty()))){pendingUpdate=nullptr;showUpdate(result);}
    else if(trayReady){tray.uFlags=NIF_INFO;wcscpy_s(tray.szInfoTitle,L"鼠卫兵有新版本");wcscpy_s(tray.szInfo,L"打开鼠卫兵，查看并确认更新。");tray.dwInfoFlags=NIIF_INFO;Shell_NotifyIconW(NIM_MODIFY,&tray);tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP|NIF_SHOWTIP;}
}
static void about(){
    if(pendingUpdate){auto result=pendingUpdate;pendingUpdate=nullptr;showUpdate(result);return;}
    TASKDIALOG_BUTTON buttons[]={{101,L"打开 GitHub 首页"},{102,L"检查更新"},{103,L"查看许可证"}};
    HWND owner=dialogOwner();
    TASKDIALOGCONFIG dialog{};dialog.cbSize=sizeof(dialog);dialog.hwndParent=owner;dialog.dwFlags=TDF_ALLOW_DIALOG_CANCELLATION|TDF_POSITION_RELATIVE_TO_WINDOW|(cfg.autoUpdates?TDF_VERIFICATION_FLAG_CHECKED:0);dialog.pszWindowTitle=L"软件更新";dialog.pszMainInstruction=L"鼠卫兵 · GitHub Release";dialog.pszContent=L"发现更高版本后，经确认再下载、校验并重启。";dialog.pszVerificationText=L"启动时自动检查更新";dialog.cButtons=3;dialog.pButtons=buttons;int choice=0;BOOL automatic=cfg.autoUpdates;
    if(SUCCEEDED(showPrompt(&dialog,&choice,nullptr,&automatic))){cfg.autoUpdates=automatic!=FALSE;persist();if(choice==101)ShellExecuteW(owner,L"open",L"https://github.com/Phoenix1996/shuweibing",nullptr,nullptr,SW_SHOWNORMAL);if(choice==102)checkUpdates(true);if(choice==103)ShellExecuteW(owner,L"open",L"https://github.com/Phoenix1996/shuweibing/blob/main/NOTICE.md",nullptr,nullptr,SW_SHOWNORMAL);}
}
static void showPendingDialogs(){
    if(slintHost&&(!slintPanelVisible||!slintFrontendWindow()))return;
    if(pendingScan){auto result=pendingScan;pendingScan=nullptr;selectDiscovered(*result);delete result;}
    if(pendingUpdate&&startupWindows.empty()&&arrangement.rows.empty()){auto result=pendingUpdate;pendingUpdate=nullptr;showUpdate(result);}
}
static void openPanel(){if(slintHost)slintShowPanel();else{ShowWindow(mainWindow,SW_RESTORE);SetForegroundWindow(mainWindow);}showPendingDialogs();}
#include "desktop.inl"
#include "profiles.inl"
#include "quick.inl"
static void trayMenu(){
    HMENU menu=CreatePopupMenu();
    AppendMenuW(menu,MF_STRING,2001,L"打开鼠卫兵");
    if(slintHost){
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        bool busy=launchRemaining||!startupWindows.empty()||!closingWindows.empty();
        UINT flags=MF_STRING|(busy?MF_GRAYED:0);
        AppendMenuW(menu,flags,2003,(L"追加启动 "+value(Count)+L" 个").c_str());
        AppendMenuW(menu,flags,2004,(L"补齐至 "+value(Count)+L" 个").c_str());
        AppendMenuW(menu,MF_STRING,2005,L"自动排列");
        AppendMenuW(menu,MF_STRING,2006,L"静音 / 取消静音");
        AppendMenuW(menu,MF_STRING,2007,L"切换下一个窗口");
        if(launchRemaining||!startupWindows.empty())AppendMenuW(menu,MF_STRING,2008,L"取消启动与等待");
    }
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,2002,L"退出程序");
    switch(popup(menu)){
        case 2001:openPanel();break;
        case 2002:SendMessageW(mainWindow,WM_CLOSE,0,0);break;
        case 2003:beginLaunch(L"",0);break;
        case 2004:beginLaunch(L"",1);break;
        case 2005:operate(Arrange);break;
        case 2006:changeAudio();break;
        case 2007:cycleClient();break;
        case 2008:SendMessageW(mainWindow,WM_COMMAND,IDCANCEL,0);break;
    }
}
// Read the latest panel edits before a tray or global shortcut action.
// If the panel is parked, the manager already has its last saved state.
static constexpr UINT QuickReady=WM_APP+26;
static int pendingQuick=0;
static int pendingPlan=0;
#include "slint-host.inl"
static void requestQuick(int action){
    if(pendingQuick)return;
    if(slintManager&&slintReady&&slintPanelVisible&&slintOutput){
        pendingQuick=action;
        SetTimer(mainWindow,12,2000,nullptr);slintWrite("SYNC");return;
    }
    if(action==1)trayMenu();else quickAction(action);
}
static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    if(taskbarCreated&&msg==taskbarCreated){addTray();return 0;}
    switch(msg){
    case QuickReady:
        if(wp==1)trayMenu();else quickAction((int)wp);
        return 0;
    case SlintCommand:if(slintHost){slintCommand();return 0;}break;
    case SlintShow:if(slintHost){
        openPanel();
        if(wp>=1&&wp<=5){pendingPlan=(int)wp;SetTimer(w,14,200,nullptr);}
        return 0;
    }break;
    case SlintDisconnected:if(slintManager){slintDisconnected();return 0;}break;
    case WM_CREATE:{mainWindow=w;using Dpi=UINT(WINAPI*)(HWND);auto f=(Dpi)GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow");if(f)dpi=(int)f(w);createUi();if(smokeMode)SetTimer(w,9,4500,nullptr);return 0;}
    case WM_SIZE:if(slintHost)return 0;if(wp==SIZE_MINIMIZED&&trayReady){ShowWindow(w,SW_HIDE);return 0;}if(statusWindow&&wp!=SIZE_MINIMIZED){layout();InvalidateRect(w,nullptr,TRUE);}return 0;
    case WM_GETMINMAXINFO:{auto p=(MINMAXINFO*)lp;RECT r{0,0,px(640),px(detailsOpen?760:552)};using AdjustDpi=BOOL(WINAPI*)(LPRECT,DWORD,BOOL,DWORD,UINT);auto adjust=(AdjustDpi)GetProcAddress(GetModuleHandleW(L"user32.dll"),"AdjustWindowRectExForDpi");if(adjust)adjust(&r,WS_OVERLAPPEDWINDOW,FALSE,0,(UINT)dpi);else AdjustWindowRectEx(&r,WS_OVERLAPPEDWINDOW,FALSE,0);MONITORINFO mi{sizeof(mi)};if(GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&mi)){p->ptMinTrackSize.x=std::min(r.right-r.left,mi.rcWork.right-mi.rcWork.left);p->ptMinTrackSize.y=std::min(r.bottom-r.top,mi.rcWork.bottom-mi.rcWork.top);}else p->ptMinTrackSize={r.right-r.left,r.bottom-r.top};return 0;}
    case WM_DPICHANGED:{if(slintHost)return 0;dpi=HIWORD(wp);fonts();auto r=(RECT*)lp;SetWindowPos(w,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);layout();return 0;}
    case WM_SETTINGCHANGE:if(slintHost&&!cfg.theme)syncTheme();break;
    case WM_DISPLAYCHANGE:stopArrangement();screens();if(slintHost)slintSettings();return 0;
    case WM_PAINT:{
        PAINTSTRUCT paint{};HDC dc=BeginPaint(w,&paint);RECT r{};GetClientRect(w,&r);FillRect(dc,&r,background);
        auto card=[&](int top,int bottom){
            ui::rounded(dc,{px(12),px(top),r.right-px(12),bottom},ui::Paper,ui::Line,px(8));
        };
        card(76,px(208));card(220,px(396));card(404,px(448));
        bool compactFooter=compactDetailsFooter(r.bottom);
        if(detailsOpen)card(456,r.bottom-px(compactFooter?68:112));
        auto frame=[&](int id){
            RECT box{};GetWindowRect(controls[id],&box);MapWindowPoints(nullptr,w,(POINT*)&box,2);
            InflateRect(&box,px(6),px(5));
            if(id==Path)box.left-=px(24);
            ui::rounded(dc,box,ui::Paper,GetFocus()==controls[id]?ui::Accent:ui::Line,px(5));
        };
        for(int id:{Path,Count,Delay,Width,Height,Opacity})frame(id);
        if(detailsOpen)frame(Filter);
        ui::symbol(dc,{px(35),px(126),px(53),px(144)},ui::Folder,RGB(72,86,99));
        ui::rounded(dc,{px(134),px(229),px(305),px(255)},ui::Tint,ui::Tint,px(11));
        ui::symbol(dc,{px(28),px(88),px(46),px(106)},ui::Play,ui::Accent);
        ui::symbol(dc,{px(28),px(232),px(46),px(250)},ui::Window,ui::Accent);
        RECT divider{px(28),px(260),r.right-px(28),px(260)+1};
        SetDCBrushColor(dc,ui::Line);FillRect(dc,&divider,(HBRUSH)GetStockObject(DC_BRUSH));
        RECT strip{0,r.bottom-px(62),r.right,r.bottom};
        SetDCBrushColor(dc,ui::Tint);FillRect(dc,&strip,(HBRUSH)GetStockObject(DC_BRUSH));
        int shieldTop=r.bottom-px(compactFooter?59:94),infoTop=r.bottom-px(compactFooter?31:49);
        ui::symbol(dc,{px(24),shieldTop,px(43),shieldTop+px(19)},ui::Shield,ui::Accent);
        ui::symbol(dc,{px(24),infoTop,px(43),infoTop+px(19)},ui::Info,ui::Accent);
        EndPaint(w,&paint);return 0;
    }
    case WM_MEASUREITEM:
        if(wp==0&&measurePopup(*(MEASUREITEMSTRUCT*)lp))return TRUE;
        break;
    case WM_DRAWITEM:
        if(!wp&&drawPopup(*(DRAWITEMSTRUCT*)lp))return TRUE;
        drawButton((DRAWITEMSTRUCT*)lp);return TRUE;
    case WM_CTLCOLORSTATIC:{HDC dc=(HDC)wp;HWND field=(HWND)lp;SetBkMode(dc,TRANSPARENT);SetTextColor(dc,field==controls[Header]?ui::Ink:field==controls[PathState]?ui::Accent:RGB(72,86,99));if(field==statusWindow||field==controls[ClientBadge]){SetTextColor(dc,ui::Accent);SetDCBrushColor(dc,ui::Tint);return (LRESULT)GetStockObject(DC_BRUSH);}bool head=field==controls[Header]||field==controls[Subtitle]||field==controls[Icon]||field==controls[Hint];return (LRESULT)(head?background:cardBrush);}
    case WM_NOTIFY:if(((NMHDR*)lp)->hwndFrom==listWindow){auto header=(NMHDR*)lp;if(header->code==LVN_ITEMCHANGED&&!loadingList)summary();if(header->code==NM_CLICK){auto hit=(NMITEMACTIVATE*)lp;if(hit->iSubItem==4)editRowVolume(hit->iItem);else if(hit->iSubItem==5)applyRowVolume(hit->iItem);}if(header->code==NM_CUSTOMDRAW){auto draw=(NMLVCUSTOMDRAW*)lp;if(draw->nmcd.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;if(draw->nmcd.dwDrawStage==CDDS_ITEMPREPAINT)return CDRF_NOTIFYSUBITEMDRAW;if(draw->nmcd.dwDrawStage==(CDDS_ITEMPREPAINT|CDDS_SUBITEM)&&draw->iSubItem>=4)draw->clrText=RGB(35,111,106);}}if(((NMHDR*)lp)->hwndFrom==controls[About]&&(((NMHDR*)lp)->code==NM_CLICK||((NMHDR*)lp)->code==NM_RETURN))about();return 0;
    case updates::Progress:
        if(updateBusy)status(L"正在下载更新 · "+std::to_wstring(wp/1024)+L" KiB"+
            (lp>0?L" / "+std::to_wstring(lp/1024)+L" KiB（"+std::to_wstring(wp*100/lp)+L"%）":S()));
        return 0;
    case updates::Message:receiveUpdate((updates::Result*)lp);return 0;
    case WM_APP+2:{auto result=(ScanResult*)lp;EnableWindow(controls[AutoFind],TRUE);if(slintHost?(!slintPanelVisible||!slintFrontendWindow()):(!IsWindowVisible(w)||IsIconic(w))){delete pendingScan;pendingScan=result;status(L"文件夹扫描已完成，打开面板后选择客户端。");}else{selectDiscovered(*result);delete result;}return 0;}
    case WM_HOTKEY:
        if(!bossDialog&&wp>=3100&&wp<3106){requestQuick((int)wp);return 0;}
        if(!bossDialog&&bossRegistered&&(int)wp==bossRegistration&&!(GetForegroundWindow()==w&&GetFocus()==controls[BossKey]))toggleBoss();return 0;
    case TrayMessage:if(LOWORD(lp)==NIN_BALLOONUSERCLICK||LOWORD(lp)==WM_LBUTTONDBLCLK||LOWORD(lp)==NIN_SELECT||LOWORD(lp)==NIN_KEYSELECT)openPanel();else if(LOWORD(lp)==WM_CONTEXTMENU||LOWORD(lp)==WM_RBUTTONUP)requestQuick(1);return 0;
    case WM_COMMAND:if(HIWORD(wp)==EN_CHANGE&&(LOWORD(wp)==Width||LOWORD(wp)==Height)){sizeChanged(LOWORD(wp));return 0;}if(HIWORD(wp)==BN_CLICKED)switch(LOWORD(wp)){
        case IDCANCEL:if(launchRemaining||!startupWindows.empty()){stopStartup();refresh();status(L"已取消剩余启动及等待，已启动的客户端继续运行。");}return 0;
        case Browse:browse();break;case Refresh:refresh();persist();status(L"游戏窗口已刷新。");break;
        case Admin:if(confirmAdminRestart())restartAdmin();break;case BossSave:saveBossKey();break;case BossDisable:saveBossKey(true);break;
        case AutoFind:discoveryMenu();break;
        case Details:detailsOpen=!detailsOpen;set(Details,detailsOpen?L"⌄  收起窗口 / 设置":L"›  窗口选择 / 高级设置");panelSize();refresh();break;
        case Background:if(trayReady||addTray())ShowWindow(w,SW_MINIMIZE);else status(L"托盘暂时不可用，可用任务栏最小化。");break;
        case LockRatio:sizeChanged(Width);persist();break;
        case SelectAll:case SelectNone:for(int i=0;i<ListView_GetItemCount(listWindow);i++)ListView_SetCheckState(listWindow,i,LOWORD(wp)==SelectAll);break;
        case Launch:beginLaunch();break;
        case CloseAll:closeAllGames();break;
        case Mute:changeAudio();break;
        case Pick:EnableWindow(controls[Pick],FALSE);SetTimer(w,2,3000,nullptr);status(L"请在 3 秒内切换到要管理的游戏窗口。");break;
        case Resize:case Arrange:case Alpha:case Hide:case Show:operate(LOWORD(wp));break;
        case Help:{
            S description;
            if(slintHost)description=L"阴阳师窗口管家 · "+updates::currentVersion()+L" Rust / Slint\r\n作者 Phoenix Feng。感谢摸鼠小工具带来的启发。";
            help::open(dialogOwner(),instance,{description.empty()?nullptr:description.c_str(),slintBundle::available(instance)?about:nullptr});break;
        }
        }return 0;
    case WM_TIMER:switch(wp){
        case 1:launchOne();break;
        case 2:{KillTimer(w,2);EnableWindow(controls[Pick],TRUE);HWND fg=GetForegroundWindow();Target t=targetOf(fg);if(fg&&fg!=w&&t.pid!=GetCurrentProcessId()&&valid(t)&&!t.title.empty()&&(!slintHost||lower(t.process)!=L"鼠卫兵.exe")){manualTargets.push_back(t);refresh();status(L"已添加窗口："+t.title);}else status(L"没有选到有效窗口，请重试并切换到游戏。");break;}
        case 3:KillTimer(w,3);for(auto i=hidden.begin();i!=hidden.end();){if(!valid(i->second)||IsWindowVisible(i->first))i=hidden.erase(i);else ++i;}for(auto i=hiddenCompanions.begin();i!=hiddenCompanions.end();){if(!valid(i->second)||IsWindowVisible(i->first))i=hiddenCompanions.erase(i);else ++i;}saveHidden();refresh();break;
        case 4:arrangementTick();break;
        case 5:bossFinishTick();break;
        case 6:startupTick();break;
        case 7:closeTick();break;
        case 9:KillTimer(w,9);DestroyWindow(w);break;
        case 12:KillTimer(w,12);pendingQuick=0;break;
        case 14:{
            if(!slintReady||!slintFrontendWindow())return 0;
            KillTimer(w,14);int id=pendingPlan;pendingPlan=0;
            if(id<1||id>5||!startupWindows.empty())return 0;
            Settings slot;int source;
            if(!loadSettings(slotFile(id),slot,source)){status(L"快捷方式对应的方案不存在。");return 0;}
            S prompt=L"使用「"+slot.profileName+L"」并启动游戏？\n"+slot.path+L"\n数量 "+std::to_wstring(slot.count);
            if(promptBox(dialogOwner(),prompt.c_str(),L"鼠卫兵 · 方案启动",MB_YESNO|MB_DEFBUTTON2)==IDYES){
                profileMenu(id);if(cfg.profile==id&&cfg.path==slot.path)beginLaunch();
            }
            return 0;
        }
        case 13:desktopTick();break;
        case 11:
            KillTimer(w,11);refreshPending=false;
            if(slintPanelVisible||cfg.alerts||cfg.smart||cfg.snap)refresh(true);
            break;
        case 10:if(slintHost)slintTrayTick();break;
        }return 0;
    case WM_CLOSE:stopArrangement();persist();restoreHidden();DestroyWindow(w);return 0;
    case WM_DESTROY:releaseShortcuts();desktopCleanup();if(clientEvents)UnhookWinEvent(clientEvents);if(slintHost)slintShutdown();delete pendingScan;pendingScan=nullptr;delete pendingUpdate;pendingUpdate=nullptr;if(bossRegistered)UnregisterHotKey(w,bossRegistration);bossRegistered=false;if(trayReady)Shell_NotifyIconW(NIM_DELETE,&tray);trayReady=false;PostQuitMessage(0);return 0;
    }return DefWindowProcW(w,msg,wp,lp);
}
static bool selfTest(const S& dir,bool ciMode=false){
    CreateDirectoryW(dir.c_str(),nullptr);int failed=0,count=0;auto check=[&](bool ok,const char* name){count++;printf("%s %s\n",ok?"PASS":"FAIL",name);if(!ok)failed++;};
    const S player=L"C:\\游戏\\bin\\cclive_bin\\CCVideoPlayer.exe";
    auto expectedPlayer=ccPlayerPath(L"C:\\游戏\\bin\\onmyoji.exe");
    Target audioGame{nullptr,10,20};
    check(expectedPlayer==player&&belongsToCcPlayer(audioGame,expectedPlayer,10,21,30,player)
        &&!belongsToCcPlayer(audioGame,expectedPlayer,11,21,30,player)
        &&!belongsToCcPlayer(audioGame,expectedPlayer,10,19,30,player)
        &&!belongsToCcPlayer(audioGame,expectedPlayer,10,31,30,player)
        &&!belongsToCcPlayer(audioGame,expectedPlayer,10,21,30,L"D:\\other\\CCVideoPlayer.exe")
        &&ccPlayerPath(L"C:\\游戏\\bin\\Launch.exe").empty(),"CC audio is included only for a selected game's verified child and install path");
    Settings a;a.path=L"C:\\游戏目录\\Launch.exe";auto b=encode(a);Settings c;
    check(decode(b,c)&&c.path==a.path&&c.width==1113&&c.height==627,"unicode settings round trip");
    S encodedWithoutArgs((const wchar_t*)(b.data()+8),(b.size()-8)/2);S legacyArgs=encodedWithoutArgs;legacyArgs.insert(legacyArgs.find(L"filter="),L"args=--old-launch-argument\n");std::vector<unsigned char> oldArgs(8+legacyArgs.size()*sizeof(wchar_t));auto oldArgsHash=hash(legacyArgs.data(),legacyArgs.size()*sizeof(wchar_t));memcpy(oldArgs.data(),&oldArgsHash,8);memcpy(oldArgs.data()+8,legacyArgs.data(),legacyArgs.size()*sizeof(wchar_t));
    check(encodedWithoutArgs.find(L"args=")==S::npos&&decode(oldArgs,c),"launch argument setting is removed and old files remain readable");
    auto legacy=[&](int fields){
        S data((const wchar_t*)(b.data()+8),(b.size()-8)/2);
        for(auto line:{L"wednesdayFillDay=0\n",L"setupComplete=0\n",L"wednesdayReminder=0\n",L"autoUpdates=1\n",L"bossEnabled=1\n",L"bossKey=72\n",L"bossMods=3\n",fields<11?L"sharpLaunch=1\n":L"",fields<10?L"lockRatio=1\n":L""}){if(!*line)continue;auto pos=data.find(line);if(pos!=S::npos)data.erase(pos,wcslen(line));}
        std::vector<unsigned char> bytes(8+data.size()*2);auto checkSum=hash(data.data(),data.size()*2);memcpy(bytes.data(),&checkSum,8);memcpy(bytes.data()+8,data.data(),data.size()*2);return bytes;
    };
    check(decode(legacy(9),c)&&c.setupComplete&&c.wednesdayFillDay==0&&c.lockRatio&&decode(legacy(10),c)&&decode(legacy(11),c)&&c.bossEnabled&&c.bossKey=='H',"older settings skip first-use guidance, have no pending fill, and retain compatibility");
    auto customBoss=a;customBoss.bossEnabled=false;customBoss.bossKey=VK_F8;customBoss.bossMods=MOD_CONTROL|MOD_SHIFT;check(decode(encode(customBoss),c)&&!c.bossEnabled&&c.bossKey==VK_F8&&c.bossMods==(MOD_CONTROL|MOD_SHIFT),"custom boss key and disabled state round trip");
    check(validBossKey('H',MOD_CONTROL|MOD_ALT)&&validBossKey(VK_F8,0)&&!validBossKey(VK_F12,MOD_CONTROL)&&!validBossKey('H',0)&&!validBossKey(VK_CONTROL,MOD_CONTROL),"boss key rejects reserved and bare typing keys");
    check(hotkeyModifiers(hotkeyControlValue('H',MOD_CONTROL|MOD_ALT|MOD_SHIFT))==(MOD_CONTROL|MOD_ALT|MOD_SHIFT),"native hotkey modifier mapping round trip");
    S encodedSettings((const wchar_t*)(b.data()+8),(b.size()-8)/2);S legacySharp=encodedSettings;legacySharp.insert(legacySharp.find(L"bossEnabled="),L"sharpLaunch=0\n");std::vector<unsigned char> oldSharp(8+legacySharp.size()*sizeof(wchar_t));auto oldSharpHash=hash(legacySharp.data(),legacySharp.size()*sizeof(wchar_t));memcpy(oldSharp.data(),&oldSharpHash,8);memcpy(oldSharp.data()+8,legacySharp.data(),legacySharp.size()*sizeof(wchar_t));
    check(encodedSettings.find(L"sharpLaunch=")==S::npos&&decode(oldSharp,c),"sharp launch is always on, hidden from settings, and old preference files remain readable");
    auto updateSettings=a;updateSettings.autoUpdates=false;check(decode(encode(updateSettings),c)&&!c.autoUpdates,"automatic update check preference survives settings round trip");
    SYSTEMTIME wednesday{};wednesday.wYear=2026;wednesday.wMonth=10;wednesday.wDay=14;wednesday.wDayOfWeek=3;wednesday.wHour=8;
    check(!reminderDue(a,wednesday,0),"weekly game update reminder stays quiet before Wednesday nine");wednesday.wHour=9;
    check(reminderDue(a,wednesday,0),"weekly game update reminder activates at Wednesday nine for multi-launch");
    Settings preset=a;preset.fill=true;preset.profile=3;preset.profileName=L"日常双开";preset.screen=2;preset.restoreLayout=true;
    check(decode(encode(preset),c)&&c.profileName==preset.profileName&&c.profile==3&&c.screen==2&&c.restoreLayout&&c.fill&&
        launchCount(c,wednesday,1)==1&&launchCount(c,wednesday,3)==0&&!fillDue(c,wednesday),"preset persists independently of the weekly one-time fill");
    preset.theme=2;preset.shortcuts[1]=MAKEWORD('M',MOD_ALT|MOD_CONTROL);preset.destinations[19]=2;
    check(decode(encode(preset),c)&&c.theme==2&&c.shortcuts[1]==preset.shortcuts[1]&&c.destinations[19]==2,
        "theme, independent hotkeys and per-ordinal monitor survive round trip");
    auto invalidRoute=preset;invalidRoute.destinations[0]=256;
    check(!decode(encode(invalidRoute),c),"invalid screen assignment is rejected");
    preset.aliases[0]=L"测试一";preset.devices[0]=L"monitor-a";preset.smart=1;preset.edge=1;preset.miniAlpha=75;preset.theme=3;
    check(decode(encode(preset),c)&&c.aliases[0]==preset.aliases[0]&&c.devices[0]==preset.devices[0]&&
        c.smart&&c.edge&&c.miniAlpha==75&&c.theme==3,"preview preferences survive settings round trip");
    preset.miniAlpha=0;check(!decode(encode(preset),c),"reject invisible panel settings");
    auto reminded=a;reminded.wednesdayReminder=reminderDay(wednesday);check(decode(encode(reminded),c)&&!reminderDue(c,wednesday,0),"weekly reminder date persists and suppresses repeats after restart");
    wednesday.wDay=21;check(reminderDue(reminded,wednesday,0),"next Wednesday receives a new reminder");wednesday.wDayOfWeek=4;check(!reminderDue(a,wednesday,2),"other weekdays never show the update reminder");wednesday.wDayOfWeek=3;auto single=a;single.count=1;check(!reminderDue(single,wednesday,0)&&reminderDue(single,wednesday,2),"single launch stays quiet unless multiple clients already exist");
    auto fill=a;fill.wednesdayFillDay=reminderDay(wednesday);fill.setupComplete=true;
    check(decode(encode(fill),c)&&c.setupComplete&&fillDue(c,wednesday)&&launchCount(c,wednesday,1)==1&&launchCount(c,wednesday,0)==2&&launchCount(c,wednesday,2)==0&&launchCount(c,wednesday,3)==0,"pending Wednesday fill survives restart and only starts the missing clients");
    wednesday.wDay++;check(!fillDue(fill,wednesday)&&launchCount(fill,wednesday,1)==2&&launchCount(a,wednesday,2)==2,"fill expires next day and ordinary launches still append the configured count");
    check(sharpCompatibility(L"~ RUNASADMIN DPIUNAWARE GdiDpiScaling HighDpiAware")==L"RUNASADMIN HIGHDPIAWARE","sharp launch replaces conflicting DPI flags and preserves other compatibility flags");
    auto launchEnv=launchEnvironment(true);bool envGood=launchEnv.size()>2&&launchEnv[launchEnv.size()-1]==0&&launchEnv[launchEnv.size()-2]==0;int layers=0;
    for(auto p=launchEnv.data();envGood&&*p;p+=wcslen(p)+1)if(lower(p).rfind(L"__compat_layer=",0)==0){layers++;if(S(p).find(L"HIGHDPIAWARE")==S::npos)envGood=false;}
    check(envGood&&layers==1,"private Unicode launch environment has exactly one DPI override and double terminator");
    auto damaged=b;damaged.back()^=0x55;check(!decode(damaged,c),"checksum rejects corruption");
    check(!decode(std::vector<unsigned char>(182,0),c),"zero-filled settings rejected");
    check(!decode(std::vector<unsigned char>(1,0),c),"truncated settings rejected");
    auto bad=a;bad.opacity=0;check(!decode(encode(bad),c),"out-of-range settings rejected");
    S p=dir+L"\\test-settings.dat";DeleteFileW(p.c_str());DeleteFileW((p+L".bak").c_str());
    check(saveSettings(p,a),"atomic first save");a.width=1200;check(saveSettings(p,a),"atomic subsequent save and backup");int source;
    check(loadSettings(p,c,source)&&source==0&&c.width==1200,"load current settings");
    unsigned char zero[182]{};atomicWrite(p,zero,sizeof(zero));check(loadSettings(p,c,source)&&source==1&&c.width==1113,"corruption recovers valid backup");
    atomicWrite(p+L".bak",zero,sizeof(zero));check(!loadSettings(p,c,source)&&source==2,"both corrupt returns defaults path");
    bool fits=true;for(int n=1;n<=20;n++){RECT work{-1920,-200,0,880};auto cells=stackRight(std::vector<SIZE>(n,{240,160}),work);if(cells.size()!=(size_t)n){fits=false;break;}for(auto cell:cells)if(cell.x<work.left||cell.y<work.top||cell.x+cell.w>work.right||cell.y+cell.h>work.bottom||cell.w!=240||cell.h!=160)fits=false;}
    check(fits,"right stack fits 1-20 windows without resizing, negative origin");
    auto vertical=stackRight(std::vector<SIZE>(5,{320,240}),{0,0,1920,1080});
    check(vertical.size()==5&&vertical[0].x==1600&&vertical[0].y==0&&vertical[1].x==1600&&vertical[1].y==248&&vertical[3].x==1600&&vertical[4].x==1272&&vertical[4].y==0,"fills right column top-down before extending left");
    auto edge=stackRight(std::vector<SIZE>(3,{320,240}),{0,0,1000,488});check(edge.size()==3&&edge[1].y==248&&edge[2].y==0&&edge[2].x<edge[1].x,"exact vertical fit includes gap");
    check(stackRight(std::vector<SIZE>(2,{320,240}),{0,0,400,400}).empty(),"screen overflow rejected without shrinking");
    auto mixed=stackRight({{300,240},{320,240},{280,300}},{-1000,-200,0,300});check(mixed.size()==3&&mixed[0].x+mixed[0].w==0&&mixed[1].x+mixed[1].w==0&&mixed[2].x+mixed[2].w==-328,"different border widths right-aligned and separate columns");
    check(pairedDimension(980,1113,627)==552&&pairedDimension(552,627,1113)==980,"game default aspect ratio counterpart rounding");
    int n=0;check(!number(L"99999999",1,20,n)&&!number(L"-1",1,20,n)&&number(L"20",1,20,n),"numeric boundaries");
    check(matches(L"阴阳师-网易游戏",L"onmyoji.exe",L"onmyoji;YysLauncher")&&!matches(L"yys 阴阳师攻略",L"msedge.exe",L"onmyoji;YysLauncher"),"process filters exclude browser title matches");
    // Integration uses only our own synthetic window, never the user's programs.
    HWND fake=CreateWindowExW(0,L"STATIC",L"SWB Self Test",WS_OVERLAPPEDWINDOW,0,0,320,240,nullptr,nullptr,instance,nullptr);Target t=targetOf(fake);
    check(valid(t),"window identity includes process birth time");auto wrong=t;wrong.born++;check(!valid(wrong),"stale identity rejected");
    check(transparency(t,70)&&transparency(t,100),"native transparency applied and layer removed");
    check(clientResize(t,640,360),"native resize request");RECT actual{};GetClientRect(fake,&actual);check(actual.right==640&&actual.bottom==360,"client dimensions are exact");
    HWND overlay=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,L"STATIC",L"SWB Test Overlay",WS_POPUP|WS_VISIBLE,0,0,80,40,fake,nullptr,instance,nullptr);auto related=companions(t);check(related.size()==1&&related[0].hwnd==overlay,"same-process topmost companion is associated with its game window");
    configDir=dir;hidden[t.hwnd]=t;for(auto& extra:related)hiddenCompanions[extra.hwnd]=extra;check(saveHidden(),"hidden identity journal saved");ShowWindow(fake,SW_HIDE);ShowWindow(overlay,SW_HIDE);hidden.clear();hiddenCompanions.clear();loadHidden();check(hidden.size()==1&&hiddenCompanions.size()==1&&valid(hidden.begin()->second)&&valid(hiddenCompanions.begin()->second),"hidden game and companion recovered from journal");restoreHidden();
    MSG pending{};for(int i=0;i<4;i++){while(PeekMessageW(&pending,nullptr,0,0,PM_REMOVE)){TranslateMessage(&pending);DispatchMessageW(&pending);}Sleep(20);}check(IsWindowVisible(fake)!=0&&IsWindowVisible(overlay)!=0,"hidden game and topmost companion restored together");
    DestroyWindow(overlay);DestroyWindow(fake);check(!valid(t),"destroyed window rejected");saved.clear();hidden.clear();hiddenCompanions.clear();
    INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_LISTVIEW_CLASSES|ICC_STANDARD_CLASSES|ICC_HOTKEY_CLASS|ICC_LINK_CLASS};InitCommonControlsEx(&cc);background=CreateSolidBrush(ui::Canvas);cardBrush=CreateSolidBrush(ui::Paper);
    WNDCLASSW wc{};wc.hInstance=instance;wc.lpszClassName=L"SWB.TestPanel";wc.lpfnWndProc=proc;RegisterClassW(&wc);
    HWND panel=CreateWindowExW(0,wc.lpszClassName,L"SWB Test Panel",WS_OVERLAPPEDWINDOW,0,0,600,450,nullptr,nullptr,instance,nullptr);panelSize();RECT client{};GetClientRect(panel,&client);
    check(panel&&client.right==px(640)&&client.bottom==px(552)&&!(GetWindowLongPtrW(listWindow,GWL_STYLE)&WS_VISIBLE),"compact panel size and collapsed list");
    check(controls[BossKey]&&value(Hint)==adminHint(false)&&IsWindowEnabled(controls[Admin]),"native boss key control and normal privilege hint are available");
    check(adminHint(true)!=adminHint(false)&&adminHint(true).find(L"管理员")!=S::npos,"administrator hint distinguishes elevated execution");
    RECT footer{};GetWindowRect(statusWindow,&footer);MapWindowPoints(nullptr,panel,(POINT*)&footer,2);check(footer.left==px(52)&&footer.right==client.right-px(24)&&footer.bottom<=client.bottom-px(10),"footer horizontal and bottom padding");
    set(Width,L"980");check(value(Height)==L"552","editing width uses fixed 16:9 with ceiling height");set(Height,L"627");check(value(Width)==L"1114"&&gameHeight(1113)==627,"editing height and legacy 1113 width obey integer 16:9 rules");
    SendMessageW(controls[LockRatio],BM_SETCHECK,BST_UNCHECKED,0);set(Width,L"900");set(Height,L"700");Settings custom;check(IsWindowEnabled(controls[LockRatio])&&collect(custom,false)&&!custom.lockRatio&&custom.width==900&&custom.height==700,"unlocking aspect ratio accepts independently entered client width and height");Settings restored;check(decode(encode(custom),restored)&&!restored.lockRatio&&restored.width==900&&restored.height==700,"custom dimensions and unlocked state survive settings round trip");SendMessageW(controls[LockRatio],BM_SETCHECK,BST_CHECKED,0);SendMessageW(panel,WM_COMMAND,MAKEWPARAM(LockRatio,BN_CLICKED),0);check(value(Height)==L"507","locking 16:9 again recomputes ceiling height from the current width");
    set(Width,L"7680");Settings largest;check(value(Height)==L"4320"&&collect(largest,false),"largest supported 16:9 size is accepted");set(Width,L"7681");check(!collect(largest,false),"size outside supported bounds is rejected");set(Width,L"980");
    // Exercise the same measured geometry and move-only path used by the Arrange button.
    auto monitor=MonitorFromWindow(panel,MONITOR_DEFAULTTONEAREST);MONITORINFO mi{sizeof(mi)};GetMonitorInfoW(monitor,&mi);
    HWND one=CreateWindowExW(0,L"STATIC",L"Arrange Test 1",WS_OVERLAPPEDWINDOW,mi.rcWork.right+100,mi.rcWork.top,300,180,nullptr,nullptr,instance,nullptr);
    HWND two=CreateWindowExW(WS_EX_CLIENTEDGE,L"STATIC",L"Arrange Test 2",WS_OVERLAPPEDWINDOW,mi.rcWork.right+100,mi.rcWork.top,320,180,nullptr,nullptr,instance,nullptr);
    std::vector<Target> rows{targetOf(one),targetOf(two)};RECT beforeOne{},beforeTwo{},afterOne{},afterTwo{};
    GetWindowRect(one,&beforeOne);GetWindowRect(two,&beforeTwo);
    bool began=beginArrangement(rows,monitor),duplicate=!beginArrangement(rows,monitor);for(int i=0;i<8&&!arrangement.rows.empty();i++)arrangementTick();
    GetWindowRect(one,&afterOne);GetWindowRect(two,&afterTwo);
    check(began&&duplicate&&arrangement.rows.empty()&&IsWindowEnabled(controls[Arrange]),"arrange coalesces duplicate requests and completes");
    check(afterOne.right==mi.rcWork.right&&afterTwo.right==mi.rcWork.right&&afterOne.top==mi.rcWork.top&&afterTwo.top==afterOne.bottom+8,"native actual window bounds align at right edge without overflow");
    bool stable=true;for(int repeat=0;repeat<10;repeat++){
        beginArrangement(rows,monitor);for(int i=0;i<8&&!arrangement.rows.empty();i++)arrangementTick();
        RECT r1{},r2{};GetWindowRect(one,&r1);GetWindowRect(two,&r2);
        if(!EqualRect(&r1,&afterOne)||!EqualRect(&r2,&afterTwo))stable=false;
    }
    check(stable&&afterOne.right-afterOne.left==beforeOne.right-beforeOne.left&&afterOne.bottom-afterOne.top==beforeOne.bottom-beforeOne.top&&afterTwo.right-afterTwo.left==beforeTwo.right-beforeTwo.left&&afterTwo.bottom-afterTwo.top==beforeTwo.bottom-beforeTwo.top,"ten repeated arrangements preserve exact size and position despite different input dimensions");
    SetWindowPos(one,nullptr,mi.rcWork.left,mi.rcWork.top,mi.rcWork.right-mi.rcWork.left+100,180,SWP_NOZORDER|SWP_NOACTIVATE);GetWindowRect(one,&beforeOne);GetWindowRect(two,&beforeTwo);
    beginArrangement(rows,monitor);arrangementTick();GetWindowRect(one,&afterOne);GetWindowRect(two,&afterTwo);
    check(arrangement.rows.empty()&&EqualRect(&beforeOne,&afterOne)&&EqualRect(&beforeTwo,&afterTwo),"oversized measured window cancels before moving or resizing any window");
    beginArrangement({targetOf(two)},monitor);DestroyWindow(two);arrangementTick();check(arrangement.rows.empty(),"destroyed target cancels pending arrangement");
    DestroyWindow(one);saved.clear();
    using ThreadContext=HANDLE(WINAPI*)(HANDLE);auto setContext=(ThreadContext)GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetThreadDpiAwarenessContext");
    HANDLE original=setContext?setContext((HANDLE)(INT_PTR)-1):nullptr;
    HWND unaware=CreateWindowExW(0,L"STATIC",L"Arrange DPI unaware test",WS_OVERLAPPEDWINDOW,0,0,300,180,nullptr,nullptr,instance,nullptr);
    if(original)setContext(original);RECT beforeUnaware{},afterUnaware{};GetWindowRect(unaware,&beforeUnaware);
    beginArrangement({targetOf(unaware)},monitor);for(int i=0;i<8&&!arrangement.rows.empty();i++)arrangementTick();GetWindowRect(unaware,&afterUnaware);
    check(original&&arrangement.rows.empty()&&afterUnaware.right==mi.rcWork.right&&afterUnaware.top==mi.rcWork.top&&afterUnaware.right-afterUnaware.left==beforeUnaware.right-beforeUnaware.left&&afterUnaware.bottom-afterUnaware.top==beforeUnaware.bottom-beforeUnaware.top,"DPI unaware target right-aligned in physical pixels with exact size preserved");DestroyWindow(unaware);saved.clear();
    S probe=folderOf(dir)+L"\\dpi-probe.exe";
    if(fileExists(probe)){
        auto runProbe=[&](bool sharp){
            S output=dir+(sharp?L"\\probe-sharp.txt":L"\\probe-normal.txt");S command=L"\""+probe+L"\" \""+output+L"\"";std::vector<wchar_t> args(command.begin(),command.end());args.push_back(0);
            auto environment=launchEnvironment(sharp);STARTUPINFOW startup{sizeof(startup)};startup.dwFlags=STARTF_USESHOWWINDOW;startup.wShowWindow=SW_HIDE;PROCESS_INFORMATION child{};
            if(!CreateProcessW(probe.c_str(),args.data(),nullptr,nullptr,FALSE,CREATE_UNICODE_ENVIRONMENT,environment.data(),nullptr,&startup,&child))return false;
            bool done=WaitForSingleObject(child.hProcess,5000)==WAIT_OBJECT_0;if(!done)TerminateProcess(child.hProcess,1);CloseHandle(child.hThread);CloseHandle(child.hProcess);
            std::vector<unsigned char> bytes;if(!done||!readBytes(output,bytes))return false;std::string line(bytes.begin(),bytes.end());
            return sharp?line.rfind("awareness=2 ",0)==0||line.rfind("awareness=1 ",0)==0:line.rfind("awareness=0 ",0)==0;
        };
        check(runProbe(false)&&runProbe(true),"real child process uses same launch environment to switch from DPI unaware to aware");
        S installation=dir+L"\\多开测试 带空格";CreateDirectoryW(installation.c_str(),nullptr);CreateDirectoryW((installation+L"\\bin").c_str(),nullptr);
        unsigned char placeholder=0;atomicWrite(installation+L"\\Launch.exe",&placeholder,1);CopyFileW(probe.c_str(),(installation+L"\\bin\\onmyoji.exe").c_str(),FALSE);
        LaunchSpec resolved;S error;bool resolvedOk=resolveLaunch(installation+L"\\Launch.exe",L"--sample \"中文参数\"",resolved,error);
        check(resolvedOk&&resolved.directClient&&resolved.executable==installation+L"\\bin\\onmyoji.exe"&&resolved.directory==installation&&resolved.args==L"--sample \"中文参数\"","launcher resolves to independent client with root working directory and unchanged arguments");
        LaunchSpec direct;check(resolveLaunch(installation+L"\\bin\\onmyoji.exe",L"",direct,error)&&direct.directory==installation&&direct.directClient,"explicit bin client also uses installation root as working directory");
        CreateDirectoryW((installation+L"\\incomplete").c_str(),nullptr);atomicWrite(installation+L"\\incomplete\\Launch.exe",&placeholder,1);
        check(!resolveLaunch(installation+L"\\incomplete\\Launch.exe",L"",direct,error)&&error.find(L"bin\\onmyoji.exe")!=S::npos,"missing independent client rejects launch without falling back to launcher");
        check(!resolveLaunch(L"",L"",direct,error)&&error.find(L"尚未设置")!=S::npos&&!resolveLaunch(installation,L"",direct,error)&&error.find(L"扫描所选文件夹")!=S::npos&&!resolveLaunch(installation+L"\\missing.exe",L"",direct,error)&&error.find(L"已移动")!=S::npos,"path diagnostics distinguish an empty path, directory selection, and missing executable");
        std::vector<PROCESS_INFORMATION> children;std::vector<Target> windows;bool preserved=true,rootDirectory=true;
        // Three starts use the production spawn path; the placeholder Launch.exe cannot run.
        for(int launch=0;launch<3;launch++){
            S record=installation+L"\\instance-"+std::to_wstring(launch)+L".txt";DeleteFileW(record.c_str());
            resolveLaunch(installation+L"\\Launch.exe",L"--hold \""+record+L"\"",resolved,error);PROCESS_INFORMATION child{};
            if(!spawnClient(resolved,true,child)){preserved=false;break;}CloseHandle(child.hThread);child.hThread=nullptr;children.push_back(child);
            std::vector<unsigned char> bytes;ULONGLONG end=GetTickCount64()+4000;bool ready=false;
            while(GetTickCount64()<end){if(readBytes(record,bytes)&&bytes.size()>=8&&bytes.size()%2==0){ready=true;break;}if(WaitForSingleObject(child.hProcess,20)==WAIT_OBJECT_0)break;}
            if(!ready){preserved=false;break;}S contents((const wchar_t*)bytes.data(),bytes.size()/2);auto line=contents.find(L'\n');
            if(line==S::npos){preserved=false;break;}HWND window=(HWND)(uintptr_t)_wcstoui64(contents.c_str()+1,nullptr,10);Target target=targetOf(window);
            if(!valid(target)||target.pid!=child.dwProcessId){preserved=false;break;}windows.push_back(target);if(contents.substr(line+1)!=installation)rootDirectory=false;
            for(auto& previous:windows)if(!valid(previous))preserved=false;
            for(auto& previous:children)if(WaitForSingleObject(previous.hProcess,0)!=WAIT_TIMEOUT)preserved=false;
        }
        check(preserved&&windows.size()==3&&windows[0].pid!=windows[1].pid&&windows[1].pid!=windows[2].pid,"three repeated independent starts keep all earlier process and window identities alive");
        check(rootDirectory&&windows.size()==3,"all independent starts receive correct Unicode working directory");
        for(auto& window:windows)if(valid(window))PostMessageW(window.hwnd,WM_CLOSE,0,0);
        for(auto& child:children){if(WaitForSingleObject(child.hProcess,2000)!=WAIT_OBJECT_0)TerminateProcess(child.hProcess,1);CloseHandle(child.hProcess);}
    }
    configPath=dir+L"\\manager-settings.dat";
    bool registered=false;int testKey=VK_F6,testMods=MOD_CONTROL|MOD_ALT|MOD_SHIFT;
    for(;testKey<=VK_F11;testKey++)if(registerBoss(true,testKey,testMods,false)){registered=true;break;}
    check(registered,"global boss key registration");cfg.bossKey=testKey;cfg.bossMods=testMods;cfg.bossEnabled=registered;
    int collisionKey='A';bool reserved=false;for(;collisionKey<='Z';collisionKey++)if(RegisterHotKey(panel,3099,testMods|MOD_NOREPEAT,collisionKey)){reserved=true;break;}
    int previousId=bossRegistration;
    check(reserved&&!registerBoss(true,collisionKey,testMods,false)&&bossRegistered&&bossRegistration==previousId&&registeredKey==testKey,"conflicting boss key preserves original registration");
    check(!bindShortcut(1,MAKEWORD(collisionKey,testMods),false).empty()&&!quickIds[1],"occupied quick action chord is rejected");
    check(reserved&&!applyBossKey(cfg,true,hotkeyControlValue(collisionKey,testMods)).empty()&&cfg.bossKey==testKey&&bossRegistration==previousId,"saving a conflicting boss key preserves the shortcut and settings");
    if(reserved)UnregisterHotKey(panel,3099);
    SendMessageW(controls[BossKey],HKM_SETHOTKEY,hotkeyControlValue(testKey,testMods),0);saveBossKey();Settings loadedBoss;int bossSource=0;
    check(loadSettings(configPath,loadedBoss,bossSource)&&loadedBoss.bossKey==testKey&&loadedBoss.bossMods==testMods,"custom boss key saved through native settings controls");
    HWND visible=CreateWindowExW(0,L"STATIC",L"Boss Visible Test",WS_OVERLAPPEDWINDOW|WS_VISIBLE,0,0,320,180,nullptr,nullptr,instance,nullptr);
    HWND prehidden=CreateWindowExW(0,L"STATIC",L"Boss Prehidden Test",WS_OVERLAPPEDWINDOW,0,0,320,180,nullptr,nullptr,instance,nullptr);
    Target vt=targetOf(visible),pt=targetOf(prehidden);hidden[prehidden]=pt;
    auto finishBoss=[&](){ULONGLONG end=GetTickCount64()+2200;while(bossBusy&&GetTickCount64()<end){MSG message{};while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}bossFinishTick();Sleep(20);}};
    toggleBossRows({vt,pt});finishBoss();
    check(bossActive&&!bossBusy&&!IsWindowVisible(visible)&&bossHidden.size()==1&&bossHidden.count(visible),"boss key hides only visible targets and journals ownership");
    toggleBossRows({pt});finishBoss();
    check(!bossActive&&IsWindowVisible(visible)&&!IsWindowVisible(prehidden)&&hidden.count(prehidden)&&!hidden.count(visible),"boss restore uses original batch and preserves previously hidden windows");
    toggleBossRows({vt});finishBoss();DestroyWindow(visible);toggleBossRows({});finishBoss();check(!bossActive&&bossHidden.empty(),"closed boss target is safely discarded on restore");
    DestroyWindow(prehidden);hidden.clear();bossHidden.clear();saveBossKey(true);check(!bossRegistered&&!cfg.bossEnabled,"boss key disabled and unregistered from settings");
    S scanRoot=dir+L"\\directory-discovery",nested=scanRoot+L"\\Netease",game=nested+L"\\yys";CreateDirectoryW(scanRoot.c_str(),nullptr);CreateDirectoryW(nested.c_str(),nullptr);CreateDirectoryW(game.c_str(),nullptr);CreateDirectoryW((game+L"\\bin").c_str(),nullptr);
    unsigned char dummy=0;atomicWrite(game+L"\\launch.exe",&dummy,1);auto scanned=scanGameFolder(scanRoot);std::vector<S> fromBin;launchersIn(fromBin,game+L"\\bin");
    check(scanned.paths.size()==1&&lower(scanned.paths.front())==lower(game+L"\\launch.exe")&&!scanned.limited,"selected folder scan finds nested launcher");
    check(fromBin.size()==1&&lower(fromBin.front())==lower(game+L"\\launch.exe"),"running executable bin directory maps to parent launcher");
    addGamePath(fromBin,game+L"\\LAUNCH.EXE");addGamePath(fromBin,game+L"\\missing.exe");check(fromBin.size()==1,"directory candidates deduplicate case and ignore missing executables");
    check(scanGameFolder(scanRoot+L"\\missing").paths.empty(),"missing scan folder returns no candidates");
    check(S(OfficialDownload)==L"https://yys.163.com/zmb/","official download uses user supplied URL");
    detailsOpen=true;panelSize();check((GetWindowLongPtrW(listWindow,GWL_STYLE)&WS_VISIBLE)&&(GetWindowLongPtrW(controls[BossKey],GWL_STYLE)&WS_VISIBLE),"window selection and boss key settings expand");
    check(!childHasCaption(panel,L"恢复布局")&&!childHasCaption(panel,L"停止启动")&&!childHasCaption(panel,L"清晰启动 · 避免系统拉伸（新启动生效）")&&!childHasCaption(panel,L"参数"),"removed layout, startup cancel, sharp launch, and argument controls are absent");
    auto centerMatches=[](int labelId,int fieldId){RECT a{},b{};if(!GetWindowRect(controls[labelId],&a)||!GetWindowRect(controls[fieldId],&b))return false;int delta=abs((a.top+a.bottom)-(b.top+b.bottom));if(delta>2)printf("ALIGN ids=%d,%d label=%ld,%ld field=%ld,%ld dpi=%d\n",labelId,fieldId,a.top,a.bottom,b.top,b.bottom,dpi);return delta<=2;};
    check(centerMatches(LPath,Path)&&centerMatches(LCount,Count)&&centerMatches(LDelay,Delay)&&centerMatches(LFilter,Filter)&&centerMatches(LWidth,Width)&&centerMatches(LHeight,Height)&&centerMatches(LScreen,Screen)&&centerMatches(LOpacity,Opacity)&&centerMatches(LBoss,BossEnabled),"labels align vertically with their input controls");
    RECT hideRect{},showRect{},panelClient{};GetClientRect(panel,&panelClient);GetWindowRect(controls[Hide],&hideRect);GetWindowRect(controls[Show],&showRect);MapWindowPoints(nullptr,panel,(POINT*)&hideRect,2);MapWindowPoints(nullptr,panel,(POINT*)&showRect,2);
    check(abs(hideRect.right+px(8)-showRect.left)<=1&&abs(showRect.right-(panelClient.right-px(28)))<=1,"hide and show buttons align to the right edge");
    RECT allRect{},noneRect{},refreshRect{};GetWindowRect(controls[SelectAll],&allRect);GetWindowRect(controls[SelectNone],&noneRect);GetWindowRect(controls[Refresh],&refreshRect);MapWindowPoints(nullptr,panel,(POINT*)&allRect,2);MapWindowPoints(nullptr,panel,(POINT*)&noneRect,2);MapWindowPoints(nullptr,panel,(POINT*)&refreshRect,2);
    check(allRect.top==noneRect.top&&allRect.top<refreshRect.top+px(300)&&abs(allRect.right+px(8)-noneRect.left)<=1,"select controls sit together above the expanded window list");
    for(int i=0;i<2;i++){LVITEMW item{};item.mask=LVIF_TEXT;item.iItem=i;item.pszText=(LPWSTR)L"完整窗口列表测试";ListView_InsertItem(listWindow,&item);}
    auto tableFits=[](){
        RECT table{},second{};GetClientRect(listWindow,&table);
        if(!ListView_GetItemRect(listWindow,1,&second,LVIR_BOUNDS))return false;
        int columns=0;for(int i=0;i<6;i++)columns+=ListView_GetColumnWidth(listWindow,i);
        bool fits=second.bottom<=table.bottom&&columns<=table.right;
        if(!fits)printf("TABLE width=%ld height=%ld rows=%ld columns=%d\n",table.right,table.bottom,second.bottom,columns);
        return fits;
    };
    check(tableFits(),"expanded table shows two complete rows and every column without horizontal clipping");
    RECT smallPanel{},expandedClient{};GetWindowRect(panel,&smallPanel);GetClientRect(panel,&expandedClient);
    int chrome=smallPanel.bottom-smallPanel.top-expandedClient.bottom;
    auto shortPanelProc=[](HWND window,UINT message,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR)->LRESULT{
        if(message==WM_GETMINMAXINFO){((MINMAXINFO*)lp)->ptMinTrackSize.y=0;return 0;}
        return DefSubclassProc(window,message,wp,lp);
    };
    SetWindowSubclass(panel,shortPanelProc,1,0);
    SetWindowPos(panel,nullptr,0,0,smallPanel.right-smallPanel.left,px(690)+chrome,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    RemoveWindowSubclass(panel,shortPanelProc,1);
    GetClientRect(panel,&expandedClient);layout();
    check(compactDetailsFooter(expandedClient.bottom)&&tableFits(),"short expanded panel preserves two rows with a compact footer");
    int originalDpi=dpi;dpi=144;fonts();panelSize();RECT panelBounds{};GetWindowRect(panel,&panelBounds);MONITORINFO work{sizeof(work)};GetMonitorInfoW(MonitorFromWindow(panel,MONITOR_DEFAULTTONEAREST),&work);
    bool panelInside=panelBounds.top>=work.rcWork.top&&panelBounds.bottom<=work.rcWork.bottom;if(!panelInside)printf("PANEL bounds=%ld,%ld work=%ld,%ld dpi=%d\n",panelBounds.top,panelBounds.bottom,work.rcWork.top,work.rcWork.bottom,dpi);check(panelInside,"expanded panel is repositioned and kept inside work area at 150 percent scale");dpi=originalDpi;fonts();panelSize();
    detailsOpen=false;panelSize();check(!(GetWindowLongPtrW(listWindow,GWL_STYLE)&WS_VISIBLE)&&!(GetWindowLongPtrW(controls[BossKey],GWL_STYLE)&WS_VISIBLE),"window list and boss settings collapse again");
    HWND readyWindow=CreateWindowExW(0,L"STATIC",L"Startup Test",WS_OVERLAPPEDWINDOW|WS_VISIBLE,0,0,640,400,nullptr,nullptr,instance,nullptr);Target readyTarget=targetOf(readyWindow);clientResize(readyTarget,640,400);StartupWindow startup{readyTarget.pid,readyTarget.born};
    bool initially=!observeStartup(startup,readyTarget,1000);for(ULONGLONG now=1250;now<2000;now+=250)initially=initially&&!observeStartup(startup,readyTarget,now);
    check(initially&&observeStartup(startup,readyTarget,2000),"one-click startup accepts stable windows before applying the configured aspect ratio");
    clientResize(readyTarget,320,180);check(!observeStartup(startup,readyTarget,3500),"startup stability restarts after window size changes");
    startupWindows.push_back(startup);launchRemaining=1;stopStartup();check(startupWindows.empty()&&launchRemaining==0&&valid(readyTarget),"stop startup cancels readiness tracking and leaves launched window alive");
    SYSTEMTIME cancelDay{};GetLocalTime(&cancelDay);cfg.wednesdayFillDay=reminderDay(cancelDay);startupWindows.push_back(startup);launchRemaining=1;fillingStartup=true;SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDCANCEL,0),0);check(startupWindows.empty()&&launchRemaining==0&&valid(readyTarget)&&cfg.wednesdayFillDay==reminderDay(cancelDay),"Escape cancels startup without closing clients or consuming the pending fill");cfg.wednesdayFillDay=0;
    S previousFilter=value(Filter);set(Filter,L"__SWB_VOLUME_TEST_ONLY__");manualTargets={readyTarget};refresh();editRowVolume(0);SetWindowTextW(rowVolumeEditor,L"37");finishVolumeEdit();wchar_t rowLevel[32]{};ListView_GetItemText(listWindow,0,4,rowLevel,32);check(S(rowLevel)==L"37"&&rowVolumes[{readyTarget.pid,readyTarget.born}]==L"37","table volume editor stores a draft only for the identified process");editRowVolume(0);SetWindowTextW(rowVolumeEditor,L"12");finishVolumeEdit(true);ListView_GetItemText(listWindow,0,4,rowLevel,32);check(S(rowLevel)==L"37","Escape discards a table volume edit without changing its previous value");ListView_SetItemText(listWindow,0,4,(LPWSTR)L"101");applyRowVolume(0);check(text(statusWindow).find(L"0–100")!=S::npos,"table volume apply rejects a value outside zero to one hundred");finishVolumeEdit(true);targets[0].born++;applyRowVolume(0);check(text(statusWindow).find(L"身份已失效")!=S::npos,"table volume apply rejects a stale process identity");manualTargets.clear();rowVolumes.clear();set(Filter,previousFilter);refresh();
    S fixturePath=dir+L"\\close-fixture.txt";S command=L"\""+probe+L"\" --close-fixture \""+fixturePath+L"\"";std::vector<wchar_t> args(command.begin(),command.end());args.push_back(0);STARTUPINFOW startupInfo{};startupInfo.cb=sizeof(startupInfo);PROCESS_INFORMATION child{};bool spawned=CreateProcessW(probe.c_str(),args.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startupInfo,&child)!=0;HWND closeWindow=nullptr;
    if(spawned){FixtureWindow fixture{child.dwProcessId};ULONGLONG end=GetTickCount64()+3000;while(!fixture.hwnd&&GetTickCount64()<end){EnumWindows(findFixtureWindow,(LPARAM)&fixture);if(!fixture.hwnd)Sleep(20);}closeWindow=fixture.hwnd;}
    Target closeTarget=targetOf(closeWindow);check(spawned&&closeWindow,"close fixture process starts with a game window");
    check(sendCloseRequests({closeTarget},false)==0&&WaitForSingleObject(child.hProcess,0)==WAIT_TIMEOUT,"normal close requires explicit confirmation");auto staleClose=closeTarget;staleClose.born++;check(sendCloseRequests({staleClose},true)==0&&WaitForSingleObject(child.hProcess,0)==WAIT_TIMEOUT,"normal close rejects stale process identity");
    check(extraClients({closeTarget,closeTarget}).empty(),"weekly single-client flow preserves one process and ignores duplicate windows");
    auto extras=extraClients({targetOf(panel),closeTarget});check(extras.size()==1&&extras[0].pid==closeTarget.pid,"weekly single-client flow closes only clients after the retained first process");
    int requested=sendCloseRequests({closeTarget,closeTarget},true);HWND exitDialog=nullptr;
    struct ExitSearch {DWORD pid;HWND hwnd;};ExitSearch search{child.dwProcessId,nullptr};
    auto findDialog=[](HWND w,LPARAM data)->BOOL{auto s=(ExitSearch*)data;DWORD pid=0;GetWindowThreadProcessId(w,&pid);if(pid==s->pid&&text(w)==L"退出游戏"){s->hwnd=w;return FALSE;}return TRUE;};
    ULONGLONG dialogUntil=GetTickCount64()+3000;while(GetTickCount64()<dialogUntil){EnumWindows(findDialog,(LPARAM)&search);if(search.hwnd&&exitConfirmButton(search.hwnd,closeTarget))break;Sleep(20);}exitDialog=search.hwnd;
    check(exitDialog&&exitConfirmButton(exitDialog,closeTarget)&&!exitConfirmButton(exitDialog,staleClose),"exit confirmation matches native prompt and live owner identity across processes");
    if(exitDialog)SetWindowTextW(exitDialog,L"其他确认");check(!exitConfirmButton(exitDialog,closeTarget),"unrelated confirmation titles are never accepted");if(exitDialog)SetWindowTextW(exitDialog,L"退出游戏");
    if(exitDialog)SetDlgItemTextW(exitDialog,0xffff,L"其他问题?");check(!exitConfirmButton(exitDialog,closeTarget),"unrelated confirmation body is never accepted");if(exitDialog)SetDlgItemTextW(exitDialog,0xffff,L"确定要离开吗?");
    std::vector<Target> closeRows{closeTarget};confirmedDialogs.clear();EnumWindows(confirmExitDialog,(LPARAM)&closeRows);bool processClosed=spawned&&WaitForSingleObject(child.hProcess,3000)==WAIT_OBJECT_0;
    check(requested==1&&processClosed&&!IsWindow(closeWindow),"confirmed normal close automatically accepts owned exit dialog without process termination");confirmedDialogs.clear();if(spawned){if(!processClosed)TerminateProcess(child.hProcess,1);CloseHandle(child.hThread);CloseHandle(child.hProcess);}
    HWND sized=CreateWindowExW(0,L"STATIC",L"Resize Arrange",WS_OVERLAPPEDWINDOW,0,0,320,200,nullptr,nullptr,instance,nullptr);Target sizedTarget=targetOf(sized);bool repeats=true;
    for(int i=0;i<10;i++){repeats=repeats&&beginArrangement({sizedTarget},monitor,640,360);for(int tick=0;tick<8&&!arrangement.rows.empty();tick++)arrangementTick();RECT c{};GetClientRect(sized,&c);repeats=repeats&&c.right==640&&c.bottom==360&&arrangement.rows.empty();}
    check(repeats,"ten size-and-arrange operations apply the configured size without progressive drift");DestroyWindow(sized);saved.clear();
    updates::selfTest(dir,probe,check);
    audio::selfTest(check);
    // Filter out every real game. Only explicitly tracked synthetic children can be arranged.
    set(Filter,L"__SHUWEIBING_TEST_ONLY__");set(Path,dir+L"\\多开测试 带空格\\Launch.exe");set(Count,L"2");set(Delay,L"500");set(Width,L"640");manualTargets.clear();targets.clear();ULONGLONG started=GetTickCount64();beginLaunch(L"--startup-fixture \""+dir+L"\\one-click.txt\"");
    ULONGLONG until=GetTickCount64()+11000;bool finished=false;
    while(GetTickCount64()<until){while(PeekMessageW(&pending,nullptr,0,0,PM_REMOVE)){TranslateMessage(&pending);DispatchMessageW(&pending);}if(launchRemaining==0&&startupWindows.empty()&&arrangement.rows.empty()){finished=true;break;}Sleep(20);}
    refresh();auto launched=targets;bool exact=finished&&launched.size()==2;
    for(auto& child:launched){RECT c{},r{};GetClientRect(child.hwnd,&c);GetWindowRect(child.hwnd,&r);exact=exact&&valid(child)&&c.right==640&&c.bottom==360&&r.right<=mi.rcWork.right&&r.left>=mi.rcWork.left&&r.top>=mi.rcWork.top&&r.bottom<=mi.rcWork.bottom;}
    check(exact,"one click launches two synthetic logo windows, waits for readiness, then sizes and arranges them");
    check(finished&&GetTickCount64()-started<5500,"ready synthetic windows arrange before the former six-second minimum wait");
    if(exact){
        check(undoItems.size()==2&&valid(undoItems.front().t),"arrangement captures only valid client placements");
        rememberPositions();check(cfg.restoreLayout&&restorePositions(true),"remember and restore both synthetic window positions");
        ListView_SetCheckState(listWindow,0,FALSE);
        check(!restorePositions(true),"layout restoration rejects mismatched client counts");
        ListView_SetCheckState(listWindow,0,TRUE);cfg.restoreLayout=false;
    }
    SYSTEMTIME today{};GetLocalTime(&today);cfg.wednesdayFillDay=reminderDay(today);persist();set(Count,L"3");beginLaunch(L"--startup-fixture \""+dir+L"\\fill-click.txt\"");
    check(launchTotal==1&&fillingStartup,"post-update click queues only one client when two of three already exist");
    until=GetTickCount64()+11000;finished=false;
    while(GetTickCount64()<until){while(PeekMessageW(&pending,nullptr,0,0,PM_REMOVE)){TranslateMessage(&pending);DispatchMessageW(&pending);}if(launchRemaining==0&&startupWindows.empty()&&arrangement.rows.empty()){finished=true;break;}Sleep(20);}
    refresh();auto filled=targets;bool kept=finished&&filled.size()==3&&cfg.wednesdayFillDay==0;for(auto& child:launched)kept=kept&&valid(child);
    check(kept,"fill preserves existing synthetic clients and clears the pending state after readiness");launched=filled;
    cfg.wednesdayFillDay=reminderDay(today);persist();set(Count,L"2");beginLaunch(L"--startup-fixture \""+dir+L"\\no-fill.txt\"");refresh();
    check(targets.size()==3&&startupWindows.empty()&&launchRemaining==0&&cfg.wednesdayFillDay==0&&text(statusWindow).find(L"无需启动")!=S::npos,"at or above the fill target, no process starts or closes and only status text is shown");
    stopStartup();stopArrangement();sendCloseRequests(launched,true);for(auto& child:launched){HANDLE p=OpenProcess(SYNCHRONIZE|PROCESS_TERMINATE,FALSE,child.pid);if(p){if(WaitForSingleObject(p,2000)!=WAIT_OBJECT_0)TerminateProcess(p,1);CloseHandle(p);}}manualTargets.clear();
    check(FindResourceW(instance,MAKEINTRESOURCEW(102),RT_RCDATA)&&FindResourceW(instance,MAKEINTRESOURCEW(103),RT_RCDATA),"standalone executable embeds project and bundled library licenses");
    if(slintBundle::available(instance)){
        check(FindResourceW(instance,MAKEINTRESOURCEW(107),RT_RCDATA)!=nullptr,"portable release embeds the Slint GPL license");
        slintHost=slintManager=true;elevated=isElevated();
        set(Filter,L"swb-slint-bundle-test");
        auto waitFor=[](auto ready){
            ULONGLONG deadline=GetTickCount64()+8000;
            MSG message{};
            while(!ready()&&GetTickCount64()<deadline){
                while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
                Sleep(20);
            }
            return ready();
        };
        auto ready=[](){return slintReady&&slintFrontendWindow();};
        bool opened=slintLaunchPanel()&&waitFor(ready);
        check(opened,"single executable launches the embedded Rust panel");
        if(opened){
            slintHidePanel();bool parked=waitFor([](){return !slintChild;});
            check(parked&&slintLaunchPanel()&&waitFor(ready),"embedded Rust panel can close for the tray and reopen");
        }
        auto panelFile=slintBundle::executable;
        slintShutdown();slintHost=slintManager=false;
        check(!panelFile.empty()&&!fileExists(panelFile),"embedded Rust panel is removed after exit");
    }
    // Hosted runners may lack Explorer; keep the full tray check on desktops.
    if(ciMode&&!FindWindowW(L"Shell_TrayWnd",nullptr))printf("SKIP system tray icon registration: no Explorer shell in CI\n");
    else check(addTray(),"system tray icon registration");
    registerBoss(true,testKey,testMods,false);DestroyWindow(panel);check(!trayReady&&!bossRegistered,"tray and boss key removed on program exit");
    printf("RESULT %d/%d passed\n",count-failed,count);return failed==0;
}
static S geometryReport(const Target& t){
    RECT r{},c{},frame{};GetWindowRect(t.hwnd,&r);GetClientRect(t.hwnd,&c);
    DwmGetWindowAttribute(t.hwnd,DWMWA_EXTENDED_FRAME_BOUNDS,&frame,sizeof(frame));
    MONITORINFO mi{sizeof(mi)};GetMonitorInfoW(MonitorFromWindow(t.hwnd,MONITOR_DEFAULTTONEAREST),&mi);
    auto rect=[](RECT x){return std::to_wstring(x.left)+L","+std::to_wstring(x.top)+L","+std::to_wstring(x.right)+L","+std::to_wstring(x.bottom);};
    auto expected=outerSize(t,c.right,c.bottom);
    using DpiFor=UINT(WINAPI*)(HWND);auto f=(DpiFor)GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow");
    using WindowContext=HANDLE(WINAPI*)(HWND);using Awareness=int(WINAPI*)(HANDLE);
    auto getContext=(WindowContext)GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetWindowDpiAwarenessContext");
    auto getAwareness=(Awareness)GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetAwarenessFromDpiAwarenessContext");
    int awareness=getContext&&getAwareness?getAwareness(getContext(t.hwnd)):-1;
    S path;HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,t.pid);
    if(process){wchar_t buffer[32768];DWORD n=32768;if(QueryFullProcessImageNameW(process,0,buffer,&n))path.assign(buffer,n);CloseHandle(process);}
    return L"  路径="+path+L"\r\n  外框="+rect(r)+L" | 客户区="+rect(c)+L" | 可见边框="+rect(frame)+L"\r\n  工作区="+rect(mi.rcWork)+L" | 窗口 DPI="+std::to_wstring(f?f(t.hwnd):96)+L" | DPI 模式="+std::to_wstring(awareness)+L"（0=不感知，1=系统，2=每屏） | 系统估算外框="+std::to_wstring(expected.cx)+L"×"+std::to_wstring(expected.cy)+L"\r\n";
}
int WINAPI wWinMain(HINSTANCE h,HINSTANCE,LPWSTR,int show){
    ui::Session graphics;instance=h;int argc=0;LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    int updateResult=updates::applyMode(argc,argv);if(updateResult>=0){LocalFree(argv);return updateResult;}
    if(argc==3&&S(argv[1])==L"--update-probe"){bool ok=updates::probe(argv[2]);LocalFree(argv);return ok?0:1;}
    if(argc==3&&S(argv[1])==L"--audio-probe"){HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);EnumWindows(enumTarget,(LPARAM)&cfg.filter);S report=L"\uFEFF鼠卫兵声音只读检查\r\n";for(auto& t:targets)if(valid(t)){auto result=audio::inspect(t.pid);report+=L"PID="+std::to_wstring(t.pid)+L" · "+t.title+L" · 独立会话="+std::to_wstring(result.matched)+L" · 共享会话="+(result.shared?L"是":L"否")+L"\r\n";}bool ok=atomicWrite(argv[2],report.data(),report.size()*2);if(SUCCEEDED(com))CoUninitialize();LocalFree(argv);return ok?0:1;}
    int requestedPlan=0;
    for(int i=1;i+1<argc;i++)if(S(argv[i])==L"--plan")number(argv[i+1],1,5,requestedPlan);
    bool diagnostics=false,discoverReport=false,ciMode=false,skipUpdate=false;int waitParent=0;
    for(int i=1;i<argc;i++){if(S(argv[i])==L"--self-test")testMode=true;if(S(argv[i])==L"--smoke-test")smokeMode=true;if(S(argv[i])==L"--slint-host")slintHost=true;if(S(argv[i])==L"--slint-manager")slintHost=slintManager=true;if(S(argv[i])==L"--expanded")detailsOpen=true;if(S(argv[i])==L"--slint-test-dir"&&i+1<argc)slintTestDir=argv[++i];if(S(argv[i])==L"--diagnose")diagnostics=true;if(S(argv[i])==L"--discover")discoverReport=true;if(S(argv[i])==L"--wait-parent"&&i+1<argc)number(argv[++i],1,99999999,waitParent);}
    if(discoverReport&&argc>2){S output=L"\uFEFF鼠卫兵自动读取客户端路径与多开入口\r\n";for(auto& path:gameCandidates()){output+=path+L"\r\n";LaunchSpec plan;S error;if(resolveLaunch(path,L"",plan,error))output+=L"  实际启动="+plan.executable+L"\r\n  工作目录="+plan.directory+L"\r\n";else output+=L"  无法追加多开="+error+L"\r\n";}bool ok=atomicWrite(argv[argc-1],output.data(),output.size()*2);LocalFree(argv);return ok?0:1;}
    if(diagnostics&&argc>2){EnumWindows(enumTarget,(LPARAM)&cfg.filter);S report=L"\uFEFF鼠卫兵窗口识别诊断\r\n筛选："+cfg.filter+L"\r\n窗口数量："+std::to_wstring(targets.size())+L"\r\n";for(auto& t:targets)report+=L"PID="+std::to_wstring(t.pid)+L" | "+t.process+L" | "+t.title+L" | 身份有效="+(valid(t)?L"是":L"否")+L"\r\n"+geometryReport(t);bool ok=atomicWrite(argv[argc-1],report.data(),report.size()*sizeof(wchar_t));LocalFree(argv);return ok?0:1;}
    for(int i=1;i<argc;i++)if(S(argv[i])==L"--ci")ciMode=true;
    for(int i=1;i<argc;i++)if(S(argv[i])==L"--skip-update-check")skipUpdate=true;
    if(testMode){S dir=argc>2?argv[argc-1]:L".";CreateDirectoryW(dir.c_str(),nullptr);FILE* file;_wfreopen_s(&file,(dir+L"\\test-results.txt").c_str(),L"w",stdout);bool ok=selfTest(dir,ciMode);fflush(stdout);LocalFree(argv);return ok?0:1;}
    LocalFree(argv);
    if(!slintHost&&slintBundle::available(instance))slintHost=slintManager=true;
    if(slintHost&&!slintManager&&(GetFileType(GetStdHandle(STD_INPUT_HANDLE))!=FILE_TYPE_PIPE||GetFileType(GetStdHandle(STD_OUTPUT_HANDLE))!=FILE_TYPE_PIPE))return 1;
    if(slintHost&&slintTestDir.empty()){
        wchar_t fixture[32768]{};
        DWORD n=GetEnvironmentVariableW(L"SWB_SLINT_TEST_DIR",fixture,ARRAYSIZE(fixture));
        if(n&&n<ARRAYSIZE(fixture))slintTestDir.assign(fixture,n);
    }
    if(!slintHost)slintTestDir.clear();
    if(waitParent){HANDLE parent=OpenProcess(SYNCHRONIZE,FALSE,waitParent);if(parent){DWORD result=WaitForSingleObject(parent,10000);CloseHandle(parent);if(result!=WAIT_OBJECT_0){MessageBoxW(nullptr,L"原窗口尚未退出，请退出原鼠卫兵后再以管理员身份运行。",L"鼠卫兵",MB_OK|MB_ICONINFORMATION);return 1;}}}
    elevated=isElevated();
    HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    // Isolated fixture commands must never discover or restore a live manager.
    const wchar_t* windowClass=slintTestDir.empty()?L"ShuWeiBing.Window":L"ShuWeiBing.SlintTest.Window";
    // A single manager avoids competing launch queues and lost hidden-window ownership.
    HANDLE mutex=CreateMutexW(nullptr,FALSE,!slintTestDir.empty()?L"Local\\ShuWeiBing.SlintTest.01":smokeMode?L"Local\\ShuWeiBing.Smoke.02":L"Local\\ShuWeiBing.Manager.01");if(!mutex){MessageBoxW(nullptr,L"无法取得程序运行锁。若已有以管理员身份运行的鼠卫兵，请先退出该程序后再打开。",L"鼠卫兵 · 启动提示",MB_OK|MB_ICONINFORMATION);if(SUCCEEDED(com))CoUninitialize();return 1;}if(GetLastError()==ERROR_ALREADY_EXISTS){HWND old=FindWindowW(windowClass,nullptr);if(old){if(GetPropW(old,L"SWB.SlintHost"))PostMessageW(old,SlintShow,requestedPlan,0);else{ShowWindow(old,SW_RESTORE);SetForegroundWindow(old);}}CloseHandle(mutex);if(SUCCEEDED(com))CoUninitialize();return 0;}
    wchar_t local[MAX_PATH]{};if(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,local)!=S_OK){MessageBoxW(nullptr,L"无法找到用户配置目录。",L"鼠卫兵",MB_OK|MB_ICONERROR);return 1;}
    configDir=slintTestDir.empty()?S(local)+L"\\ShuWeiBing":slintTestDir;CreateDirectoryW(configDir.c_str(),nullptr);configPath=configDir+L"\\settings.dat";
    int source;loadSettings(configPath,cfg,source);if(source==2&&(fileExists(configPath)||fileExists(configPath+L".bak")))cfg.setupComplete=true;if(slintTestDir.empty()){if(cfg.path.empty())cfg.path=detectGame();loadHidden();}else{cfg.path.clear();cfg.filter=L"swb-slint-fixture-01";cfg.bossEnabled=false;}
    INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_LISTVIEW_CLASSES|ICC_STANDARD_CLASSES|ICC_HOTKEY_CLASS|ICC_LINK_CLASS};InitCommonControlsEx(&cc);
    background=CreateSolidBrush(ui::Canvas);cardBrush=CreateSolidBrush(ui::Paper);WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.hInstance=h;wc.lpszClassName=windowClass;wc.lpfnWndProc=proc;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=background;wc.hIcon=LoadIconW(h,MAKEINTRESOURCEW(101));wc.hIconSm=wc.hIcon;RegisterClassExW(&wc);
    auto systemDpi=(UINT(WINAPI*)())GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForSystem");if(systemDpi)dpi=(int)systemDpi();
    RECT initial{0,0,px(640),px(552)};AdjustWindowRectEx(&initial,WS_OVERLAPPEDWINDOW,FALSE,0);
    HWND w=CreateWindowExW(0,wc.lpszClassName,L"鼠卫兵 · 轻量窗口管家",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,initial.right-initial.left,initial.bottom-initial.top,nullptr,nullptr,h,nullptr);
    if(!w)return 1;DWORD corner=2;DwmSetWindowAttribute(w,33,&corner,sizeof(corner));taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");if(slintTestDir.empty())addTray();
    if(slintHost){
        clientEvents=SetWinEventHook(EVENT_OBJECT_DESTROY,EVENT_OBJECT_SHOW,nullptr,clientChanged,0,0,
            WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
        SetPropW(w,L"SWB.SlintHost",(HANDLE)1);
        if(slintManager){
            slintPanelVisible=false;
            slintShowPanel();
            if(!slintChild&&!trayReady){DestroyWindow(w);return 1;}
            SetTimer(w,10,350,nullptr);
        }else{
            auto reader=new SlintReader{w,GetStdHandle(STD_INPUT_HANDLE)};
            auto input=CreateThread(nullptr,0,slintInput,reader,0,nullptr);
            if(!input){delete reader;DestroyWindow(w);return 1;}
            CloseHandle(input);slintSettings();slintRows();
            if(slintTestDir.empty())SetTimer(w,10,350,nullptr);
        }
    }else{ShowWindow(w,show);UpdateWindow(w);}
    if(!slintHost&&!smokeMode)firstUse();
    if((!slintHost||(slintManager&&slintBundle::available(instance)))&&slintTestDir.empty()&&!smokeMode&&!skipUpdate&&cfg.autoUpdates)checkUpdates(false);
    if(!hidden.empty())status(L"找到上次隐藏的 "+std::to_wstring(hidden.size())+L" 个窗口；点击“显示”可恢复。");
    else if(source==1)status(L"配置损坏，已恢复有效备份。窗口管理可正常使用。");else if(source==2&&fileExists(configPath))status(L"配置及备份无法读取，已使用默认设置；重新填写后会安全保存。");
    if(!smokeMode&&cfg.bossEnabled&&!registerBoss(true,cfg.bossKey,cfg.bossMods))status(L"老板键暂不可用，请展开设置更换快捷键；其余功能可正常使用。");
    if(slintHost&&requestedPlan)PostMessageW(w,SlintShow,requestedPlan,0);
    if(slintHost)desktopSetup();
    if(slintHost&&!smokeMode&&slintTestDir.empty())registerShortcuts();
    MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){if(!(help::window&&IsDialogMessageW(help::window,&msg))&&!IsDialogMessageW(w,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
    if(mutex)CloseHandle(mutex);DeleteObject(bodyFont);DeleteObject(titleFont);DeleteObject(sectionFont);DeleteObject(background);DeleteObject(cardBrush);if(SUCCEEDED(com))CoUninitialize();return (int)msg.wParam;
}

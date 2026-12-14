// Local protocol over inherited anonymous pipes. Only the UI thread touches settings and windows.
static constexpr UINT SlintCommand=WM_APP+20, SlintShow=WM_APP+21, SlintDisconnected=WM_APP+22;
static SRWLOCK slintMailboxLock=SRWLOCK_INIT;
static std::string slintMailbox;
static HANDLE slintOutput=nullptr, slintChild=nullptr;
static DWORD slintChildPid=0;
static bool slintReady=false, slintParked=false, slintReopen=false;
struct SlintReader { HWND window; HANDLE input; };
static DWORD WINAPI slintInput(void* context);

static std::string slintEncode(const S& value){
    constexpr char digits[]="0123456789abcdef";
    std::string result;result.reserve(value.size()*4);
    for(wchar_t code:value)for(int shift:{12,8,4,0})result+=digits[(code>>shift)&15];
    return result;
}
static bool slintDecode(const std::string& value,S& result){
    if(value.size()%4)return false;
    for(size_t i=0;i<value.size();i+=4){
        unsigned code=0;
        for(size_t j=i;j<i+4;j++){
            char ch=value[j];int digit=ch>='0'&&ch<='9'?ch-'0':ch>='a'&&ch<='f'?ch-'a'+10:-1;
            if(digit<0)return false;
            code=(code<<4)|digit;
        }
        if(!code)return false;
        result+=(wchar_t)code;
    }
    return true;
}
static void slintWrite(std::string line){
    HANDLE output=slintManager?slintOutput:GetStdHandle(STD_OUTPUT_HANDLE);
    if(slintManager&&(!output||!slintReady))return;
    line+='\n';DWORD written=0;
    if(!WriteFile(output,line.data(),(DWORD)line.size(),&written,nullptr)&&!slintManager)
        PostMessageW(mainWindow,WM_CLOSE,0,0);
}
static void slintEvent(const char* kind,const S& value){
    slintWrite(std::string(kind)+"\t"+slintEncode(value));
}
static S slintFrontendPath(){
    wchar_t executable[32768]{};
    DWORD length=GetModuleFileNameW(nullptr,executable,ARRAYSIZE(executable));
    return length&&length<ARRAYSIZE(executable)?folderOf(executable)+L"\\鼠卫兵.exe":L"";
}
static HWND slintFrontendWindow(){
    if(slintManager){
        struct Lookup { DWORD pid; HWND window=nullptr; } match{slintChildPid};
        if(!match.pid)return nullptr;
        EnumWindows([](HWND window,LPARAM arg)->BOOL{
            auto& target=*(Lookup*)arg;DWORD pid=0;
            GetWindowThreadProcessId(window,&pid);
            if(pid!=target.pid||!IsWindowVisible(window)||GetWindow(window,GW_OWNER)||text(window)!=L"鼠卫兵")return TRUE;
            target.window=window;return FALSE;
        },(LPARAM)&match);
        return match.window;
    }
    HWND window=FindWindowW(nullptr,L"鼠卫兵");DWORD pid=0;
    if(!window||!GetWindowThreadProcessId(window,&pid))return nullptr;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return nullptr;
    wchar_t image[32768]{};DWORD length=ARRAYSIZE(image);
    bool matches=QueryFullProcessImageNameW(process,0,image,&length)
        &&CompareStringOrdinal(image,length,slintFrontendPath().c_str(),-1,TRUE)==CSTR_EQUAL;
    CloseHandle(process);
    return matches?window:nullptr;
}
static HWND dialogOwner(){
    if(slintHost){
        if(HWND panel=slintFrontendWindow())return panel;
    }
    return mainWindow;
}
static bool slintLaunchPanel(){
    bool bundled=slintBundle::available(instance);
    auto frontend=bundled?slintBundle::prepare(instance,elevated):slintFrontendPath();
    if(frontend.empty())return false;
    SECURITY_ATTRIBUTES inherit{sizeof(inherit),nullptr,TRUE};
    HANDLE input=nullptr,output=nullptr,panelInput=nullptr,panelOutput=nullptr;
    auto closePipe=[](HANDLE pipe){if(pipe)CloseHandle(pipe);};
    auto releasePipes=[&](){closePipe(input);closePipe(output);closePipe(panelInput);closePipe(panelOutput);};
    if(!CreatePipe(&panelInput,&output,&inherit,0)||!CreatePipe(&input,&panelOutput,&inherit,0)||
       !SetHandleInformation(input,HANDLE_FLAG_INHERIT,0)||!SetHandleInformation(output,HANDLE_FLAG_INHERIT,0)){
        releasePipes();return false;
    }
    SIZE_T size=0;
    InitializeProcThreadAttributeList(nullptr,1,0,&size);
    if(!size){releasePipes();return false;}
    std::vector<unsigned char> attributes(size);
    STARTUPINFOEXW startup{};
    startup.lpAttributeList=(LPPROC_THREAD_ATTRIBUTE_LIST)attributes.data();
    if(!InitializeProcThreadAttributeList(startup.lpAttributeList,1,0,&size)){releasePipes();return false;}
    HANDLE inherited[]={panelInput,panelOutput};
    startup.StartupInfo.cb=sizeof(startup);startup.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput=panelInput;startup.StartupInfo.hStdOutput=panelOutput;startup.StartupInfo.hStdError=panelOutput;
    S command=L"\""+frontend+L"\" --slint-panel --host-pid "+std::to_wstring(GetCurrentProcessId())+(detailsOpen?L" --expanded":L"");
    PROCESS_INFORMATION child{};
    bool started=UpdateProcThreadAttribute(startup.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,inherited,sizeof(inherited),nullptr,nullptr)
        &&CreateProcessW(frontend.c_str(),command.data(),nullptr,nullptr,TRUE,EXTENDED_STARTUPINFO_PRESENT,nullptr,
            bundled?slintBundle::directory.c_str():nullptr,&startup.StartupInfo,&child);
    DeleteProcThreadAttributeList(startup.lpAttributeList);
    if(!started){releasePipes();return false;}
    closePipe(panelInput);closePipe(panelOutput);CloseHandle(child.hThread);
    auto reader=new SlintReader{mainWindow,input};
    HANDLE thread=CreateThread(nullptr,0,slintInput,reader,0,nullptr);
    if(!thread){
        delete reader;closePipe(input);closePipe(output);CloseHandle(child.hProcess);return false;
    }
    CloseHandle(thread);
    slintOutput=output;slintChild=child.hProcess;slintChildPid=child.dwProcessId;
    slintReady=false;slintParked=false;slintPanelVisible=true;
    AllowSetForegroundWindow(child.dwProcessId);
    return true;
}
static void slintShowPanel(){
    if(slintManager){
        if(slintChild&&slintParked){slintReopen=true;return;}
        if(!slintChild){
            slintReopen=false;
            if(!slintLaunchPanel())MessageBoxW(mainWindow,L"无法启动鼠卫兵界面，请检查本机文件权限后重试。",L"鼠卫兵",MB_OK|MB_ICONWARNING);
            return;
        }
    }
    slintPanelVisible=true;slintEvent("SHOW");
    if(HWND window=slintFrontendWindow()){
        if(IsIconic(window))ShowWindowAsync(window,SW_RESTORE);
        SetForegroundWindow(window);
    }
}
static void slintHidePanel(){
    unpeek();normalPanel();
    slintPanelVisible=false;
    if(slintManager){
        if(!slintChild)return;
        persist();
        slintParked=true;
        slintWrite("PARK");
    }else slintWrite("HIDE");
}
static void slintTrayTick(){
    if(previewWindow&&(!valid(previewSource)||GetForegroundWindow()!=slintFrontendWindow()))unpeek();
    if(slintManager&&slintParked&&!slintOutput){
        if(slintChild&&WaitForSingleObject(slintChild,0)==WAIT_OBJECT_0){
            CloseHandle(slintChild);slintChild=nullptr;slintChildPid=0;
        }
        if(!slintChild&&slintReopen)slintShowPanel();
    }
    if(!trayReady||!slintPanelVisible)return;
    HWND window=slintFrontendWindow();
    if(window&&IsIconic(window))slintHidePanel();
}
static void slintDisconnected(){
    if(slintOutput){CloseHandle(slintOutput);slintOutput=nullptr;}
    slintReady=false;slintPanelVisible=false;
    if(!slintParked)PostMessageW(mainWindow,WM_CLOSE,0,0);
    else{persist();slintTrayTick();}
}
static void slintShutdown(){
    slintWrite("QUIT");
    if(slintOutput){CloseHandle(slintOutput);slintOutput=nullptr;}
    if(slintChild){
        if(slintBundle::available(instance))WaitForSingleObject(slintChild,1500);
        CloseHandle(slintChild);slintChild=nullptr;
    }
    slintBundle::cleanup();
}
static std::string slintId(const Target& t){
    return std::to_string((uintptr_t)t.hwnd)+":"+std::to_string(t.pid)+":"+std::to_string(t.born);
}
// Copy a borrowed window icon to a small premultiplied RGBA buffer. No client files are opened.
static std::string clientIcon(const Target& t){
    if(!detailsOpen||!valid(t))return {};
    HICON icon=(HICON)GetClassLongPtrW(t.hwnd,GCLP_HICONSM);
    if(!icon)icon=(HICON)GetClassLongPtrW(t.hwnd,GCLP_HICON);
    if(!icon){
        DWORD_PTR handle=0;
        SendMessageTimeoutW(t.hwnd,WM_GETICON,ICON_SMALL2,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,30,&handle);
        icon=(HICON)handle;
    }
    if(!icon)return {};
    constexpr int side=24;
    BITMAPINFO info{};auto& header=info.bmiHeader;header.biSize=sizeof(header);
    header.biWidth=side;header.biHeight=-side;header.biPlanes=1;header.biBitCount=32;
    HDC dc=CreateCompatibleDC(nullptr);if(!dc)return {};
    void* raw=nullptr;HBITMAP bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&raw,nullptr,0);
    std::string out;
    if(bmp&&raw){
        HGDIOBJ old=SelectObject(dc,bmp);memset(raw,0,side*side*4);
        if(DrawIconEx(dc,0,0,icon,side,side,0,nullptr,DI_NORMAL)){
            GdiFlush();auto pixels=(unsigned char*)raw;
            constexpr char hex[]="0123456789abcdef";
            out.reserve(side*side*8);bool visible=false;
            for(int i=0;i<side*side*4;i+=4){
                if(pixels[i+3])visible=true;
                for(int k:{2,1,0,3}){
                    auto v=pixels[i+k];out+=hex[v>>4];out+=hex[v&15];
                }
            }
            if(!visible)out.clear();
        }
        SelectObject(dc,old);
    }
    if(bmp)DeleteObject(bmp);DeleteDC(dc);return out;
}
static void slintRows(){
    slintWrite("ROWS");
    for(int i=0;i<(int)targets.size();i++){
        wchar_t state[32]{},size[64]{},volume[32]{};
        ListView_GetItemText(listWindow,i,2,state,32);
        ListView_GetItemText(listWindow,i,3,size,64);
        ListView_GetItemText(listWindow,i,4,volume,32);
        slintWrite("ROW\t"+slintId(targets[i])+"\t"+slintEncode(rowTitle(i))+"\t"+
            slintEncode(state)+"\t"+slintEncode(size)+"\t"+slintEncode(volume)+"\t"+
            (ListView_GetCheckState(listWindow,i)?"1":"0")+std::string("\t")+clientIcon(targets[i]));
    }
    slintWrite("END");
}
static void slintReportPath(const S& path){
    LaunchSpec plan;S error;
    slintWrite("PATH\t"+slintEncode(path)+(resolveLaunch(path,L"",plan,error)?"\t1":"\t0"));
}
static void slintBossState(){
    slintEvent("BOSS",cfg.bossEnabled?L"老板键  "+hotkeyName(cfg.bossKey,cfg.bossMods):L"老板键已停用");
}
static void slintLaunchState(){
    if(startupWindows.empty()&&!launchRemaining)slintEvent("LAUNCH");
    else slintEvent("LAUNCH",launchRemaining
        ? L"启动中 "+std::to_wstring(launchTotal-launchRemaining)+L"/"+std::to_wstring(launchTotal)
        : L"等待窗口就绪");
}
static void slintSettings(){
    std::string line="SETTINGS";
    for(int id:{Path,Count,Delay,Width,Height,Opacity,Filter})line+="\t"+slintEncode(value(id));
    line+=SendMessageW(controls[LockRatio],BM_GETCHECK,0,0)==BST_CHECKED?"\t1":"\t0";
    line+=elevated?"\t1":"\t0";
    line+="\t"+std::to_string((int)SendMessageW(controls[Screen],CB_GETCURSEL,0,0));
    for(auto& monitor:monitors)line+="\t"+slintEncode(monitor.name);
    slintWrite(line);
    slintReportPath(value(Path));
    slintWrite(std::string("MODE\t")+(cfg.fill?"1":"0")+"\t"+slintEncode(cfg.profileName.empty()?L"方案":cfg.profileName));
    syncTheme();
    slintBossState();
    slintLaunchState();
}
static INT_PTR CALLBACK slintBossDialog(HWND dialog,UINT message,WPARAM wp,LPARAM){
    if(message==WM_INITDIALOG)dialogTheme::style(dialog);
    switch(message){
    case WM_INITDIALOG:
        bossDialog=dialog;
        SendDlgItemMessageW(dialog,IDC_BOSS_CHORD,HKM_SETHOTKEY,hotkeyControlValue(cfg.bossKey,cfg.bossMods),0);
        if(!cfg.bossEnabled){
            SetDlgItemTextW(dialog,IDC_BOSS_MESSAGE,L"老板键当前已停用。");
            EnableWindow(GetDlgItem(dialog,IDC_BOSS_DISABLE),FALSE);
        }
        return TRUE;
    case WM_COMMAND:{
        int id=LOWORD(wp);
        if(id==IDCANCEL){EndDialog(dialog,IDCANCEL);return TRUE;}
        if(id!=IDOK&&id!=IDC_BOSS_DISABLE)return FALSE;
        WORD chord=(WORD)SendDlgItemMessageW(dialog,IDC_BOSS_CHORD,HKM_GETHOTKEY,0,0);
        auto error=applyBossKey(cfg,id==IDOK,chord);
        if(error.empty())EndDialog(dialog,IDOK);
        else SetDlgItemTextW(dialog,IDC_BOSS_MESSAGE,error.c_str());
        return TRUE;
    }
    case WM_DESTROY:bossDialog=nullptr;break;
    }
    return FALSE;
}
static void slintAdmin(){
    if(slintBundle::available(instance)){restartAdmin();return;}
    if(elevated){status(L"当前已以系统管理员身份运行。");return;}
    Settings next;if(!collect(next))return;
    if(!saveSettings(configPath,next)){status(L"无法保存设置，请稍后重试。");return;}
    cfg=next;
    auto frontend=slintFrontendPath();
    if(frontend.empty())return;
    auto directory=folderOf(frontend);
    auto arguments=L"--wait-host "+std::to_wstring(GetCurrentProcessId());
    SHELLEXECUTEINFOW request{sizeof(request)};
    request.hwnd=dialogOwner();request.lpVerb=L"runas";request.lpFile=frontend.c_str();
    request.lpParameters=arguments.c_str();request.lpDirectory=directory.c_str();request.nShow=SW_SHOWNORMAL;
    if(!ShellExecuteExW(&request)){
        auto error=GetLastError();
        status(error==ERROR_CANCELLED?L"已取消管理员启动。":L"管理员启动失败。"+winError(error));
        return;
    }
    slintWrite("QUIT");PostMessageW(mainWindow,WM_CLOSE,0,0);
}
static void slintCommand(){
    std::string line;
    AcquireSRWLockExclusive(&slintMailboxLock);line.swap(slintMailbox);ReleaseSRWLockExclusive(&slintMailboxLock);
    std::vector<std::string> parts;
    for(size_t at=0;at<=line.size();){
        size_t end=line.find('\t',at);
        parts.push_back(line.substr(at,end==std::string::npos?end:end-at));
        if(end==std::string::npos)break;
        at=end+1;
    }
    const auto& action=parts.front();
    if(action=="ready"&&slintManager){
        slintReady=true;
        if(slintParked){slintWrite("PARK");return;}
        slintSettings();refresh();slintEvent("STATUS",text(statusWindow));showPendingDialogs();return;
    }
    if(action=="exit"&&slintManager){PostMessageW(mainWindow,WM_CLOSE,0,0);return;}
    if(action=="path-check"&&parts.size()==2){
        S path;if(slintDecode(parts[1],path))slintReportPath(path);return;
    }
    if(action=="updates"){about();return;}
    if(action=="project"){
        ShellExecuteW(dialogOwner(),L"open",L"https://github.com/Phoenix1996/shuweibing",nullptr,nullptr,SW_SHOWNORMAL);
        return;
    }
    if(action=="tools"){optionState();return;}
    if(action=="normal"){normalPanel();return;}
    if(action=="unpeek"){unpeek();return;}
    if((action=="peek"||action=="move")&&parts.size()>=2){
        for(int i=0;i<(int)targets.size();i++)if(slintId(targets[i])==parts[1]&&valid(targets[i])){
            if(action=="peek"){peek(targets[i]);return;}
            unpeek();
            if(parts.size()!=3||parts[2].empty())return;
            bool negative=parts[2][0]=='-';int offset=0;
            if(!number(S(parts[2].begin()+negative,parts[2].end()),1,10000,offset))return;
            int j=std::clamp(i+(negative?-offset:offset),0,(int)targets.size()-1);
            customOrder=targets;customOrder.erase(customOrder.begin()+i);customOrder.insert(customOrder.begin()+j,targets[i]);
            if(i<20&&j<20){
                auto shift=[&](auto& fields){
                    if(i<j)std::rotate(fields+i,fields+i+1,fields+j+1);
                    if(j<i)std::rotate(fields+j,fields+i,fields+i+1);
                };
                shift(cfg.aliases);shift(cfg.devices);shift(cfg.destinations);persist();
            }
            refresh();status(L"已调整当前窗口顺序。");return;
        }
        return;
    }
    if(action.size()>5&&action[4]==':'){
        int id=0;if(!number(S(action.begin()+5,action.end()),1,99,id))return;
        if(action.substr(0,4)=="slot"){profileMenu(id);slotList();}
        if(action.substr(0,4)=="tool")toolsMenu(id);
        return;
    }
    if(action=="batch:0"||action=="batch:1"||action=="batch:2"){closeAllGames(action.back()-'0');return;}
    if(action=="next"){cycleClient();return;}
    if(action=="profiles"){slotList();return;}
    if(action=="fill"||action=="append"){
        cfg.fill=action=="fill";persist();slintSettings();
        status(cfg.fill?L"补齐模式 · 只启动缺少的数量。":L"追加模式 · 每次启动指定数量。");return;
    }
    if(action=="fit"){fitWindows();return;}
    if(action=="row"&&parts.size()==2){
        for(int i=0;i<(int)targets.size();i++)if(slintId(targets[i])==parts[1]&&valid(targets[i])){
            rowMenu(targets[i],i);return;
        }
        status(L"窗口身份已改变，请刷新。");refresh();return;
    }
    if(action=="boss-settings"){
        INT_PTR result=DialogBoxParamW(instance,MAKEINTRESOURCEW(IDD_BOSS_SETTINGS),dialogOwner(),slintBossDialog,0);
        if(result==IDOK)slintBossState();
        if(result==-1)status(L"无法打开老板键设置。");
        return;
    }
    if(action=="settings"&&parts.size()==10){
        S fields[7];
        for(int i=0;i<7;i++)if(!slintDecode(parts[i+1],fields[i]))return;
        int index=0;S monitor(parts[9].begin(),parts[9].end());
        SendMessageW(controls[LockRatio],BM_SETCHECK,parts[8]=="1"?BST_CHECKED:BST_UNCHECKED,0);
        sizingFields=true;
        int ids[]={Path,Count,Delay,Width,Height,Opacity,Filter};
        for(int i=0;i<7;i++)set(ids[i],fields[i]);
        sizingFields=false;
        if(pendingQuick){
            KillTimer(mainWindow,12);PostMessageW(mainWindow,QuickReady,pendingQuick,0);pendingQuick=0;
        }
        if(number(monitor,0,32767,index)&&index<(int)monitors.size())SendMessageW(controls[Screen],CB_SETCURSEL,index,0);
        return;
    }
    if(action=="select"||action=="volume"){
        if(parts.size()!=3)return;
        for(int i=0;i<(int)targets.size();i++)if(slintId(targets[i])==parts[1]&&valid(targets[i])){
            if(action=="select"){ListView_SetCheckState(listWindow,i,parts[2]=="1");return;}
            S input(parts[2].begin(),parts[2].end());int level=0;
            if(!number(input,0,100,level)){status(L"请输入 0–100 之间的整数。");return;}
            ListView_SetItemText(listWindow,i,4,input.data());applyRowVolume(i);return;
        }
        status(L"该窗口已关闭或身份已改变，请刷新。");refresh();return;
    }
    if(action=="find"){
        auto path=detectGame();
        if(path.empty()){status(L"未找到游戏目录，请点“选择”指定启动器。");return;}
        set(Path,path);persist();slintSettings();status(L"已找到游戏路径。");return;
    }
    if(action=="details"){detailsOpen=parts.size()==2&&parts[1]=="1";refresh();return;}
    if(action=="background"){
        if((slintManager&&!slintTestDir.empty())||trayReady||addTray())slintHidePanel();
        else status(L"托盘暂不可用，可使用窗口最小化。");
        return;
    }
    if(action=="admin"){slintAdmin();return;}
    if(action=="scan"){browseGameFolder();return;}
    if(action=="pick"){SendMessageW(mainWindow,WM_COMMAND,MAKEWPARAM(Pick,BN_CLICKED),0);return;}
    static const std::map<std::string,int> commands={
        {"browse",Browse},{"refresh",Refresh},{"launch",Launch},{"close",CloseAll},{"cancel",IDCANCEL},
        {"resize",Resize},{"arrange",Arrange},{"opacity",Alpha},{"mute",Mute},{"hide",Hide},{"show",Show},
        {"all",SelectAll},{"none",SelectNone},{"help",Help}
    };
    if(auto command=commands.find(action);command!=commands.end()){
        SendMessageW(mainWindow,WM_COMMAND,MAKEWPARAM(command->second,BN_CLICKED),0);
        if(action=="browse")slintSettings();
        if(action=="all"||action=="none")slintRows();
    }
}
static DWORD WINAPI slintInput(void* context){
    auto reader=(SlintReader*)context;
    auto window=reader->window;auto input=reader->input;
    delete reader;
    std::string command;char buffer[4096];DWORD length=0;bool tooLong=false;
    while(ReadFile(input,buffer,sizeof(buffer),&length,nullptr)&&length){
        for(DWORD i=0;i<length;i++){
            if(buffer[i]=='\n'){
                if(!command.empty()&&command.back()=='\r')command.pop_back();
                if(!command.empty()&&!tooLong){
                    AcquireSRWLockExclusive(&slintMailboxLock);
                    slintMailbox.swap(command);
                    ReleaseSRWLockExclusive(&slintMailboxLock);
                    SendMessageW(window,SlintCommand,0,0);
                    if(!IsWindow(window)){CloseHandle(input);return 0;}
                }
                command.clear();tooLong=false;
            }else if(command.size()<140000)command+=buffer[i];
            else tooLong=true;
        }
    }
    CloseHandle(input);
    PostMessageW(window,slintManager?SlintDisconnected:WM_CLOSE,0,0);
    return 0;
}

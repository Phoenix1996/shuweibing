// Local protocol over inherited anonymous pipes. Only the UI thread touches settings and windows.
static constexpr UINT SlintCommand=WM_APP+20, SlintShow=WM_APP+21;
static SRWLOCK slintMailboxLock=SRWLOCK_INIT;
static std::string slintMailbox;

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
    line+='\n';DWORD written=0;
    if(!WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),line.data(),(DWORD)line.size(),&written,nullptr))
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
static void slintShowPanel(){
    slintPanelVisible=true;slintEvent("SHOW");
    if(HWND window=slintFrontendWindow()){
        if(IsIconic(window))ShowWindowAsync(window,SW_RESTORE);
        SetForegroundWindow(window);
    }
}
static void slintTrayTick(){
    if(!trayReady||!slintPanelVisible)return;
    HWND window=FindWindowW(nullptr,L"鼠卫兵");
    if(window&&IsIconic(window)&&window==slintFrontendWindow()){
        slintPanelVisible=false;slintWrite("HIDE");
    }
}
static std::string slintId(const Target& t){
    return std::to_string((uintptr_t)t.hwnd)+":"+std::to_string(t.pid)+":"+std::to_string(t.born);
}
static void slintRows(){
    slintWrite("ROWS");
    for(int i=0;i<(int)targets.size();i++){
        wchar_t state[32]{},size[64]{},volume[32]{};
        ListView_GetItemText(listWindow,i,2,state,32);
        ListView_GetItemText(listWindow,i,3,size,64);
        ListView_GetItemText(listWindow,i,4,volume,32);
        slintWrite("ROW\t"+slintId(targets[i])+"\t"+slintEncode(targets[i].title)+"\t"+
            slintEncode(state)+"\t"+slintEncode(size)+"\t"+slintEncode(volume)+"\t"+
            (ListView_GetCheckState(listWindow,i)?"1":"0"));
    }
    slintWrite("END");
}
static void slintSettings(){
    std::string line="SETTINGS";
    for(int id:{Path,Count,Delay,Width,Height,Opacity,Filter})line+="\t"+slintEncode(value(id));
    line+=SendMessageW(controls[LockRatio],BM_GETCHECK,0,0)==BST_CHECKED?"\t1":"\t0";
    line+=elevated?"\t1":"\t0";
    line+="\t"+std::to_string((int)SendMessageW(controls[Screen],CB_GETCURSEL,0,0));
    for(auto& monitor:monitors)line+="\t"+slintEncode(monitor.name);
    slintWrite(line);
}
static void slintAdmin(){
    if(elevated){status(L"当前已以系统管理员身份运行。");return;}
    Settings next;if(!collect(next))return;
    if(!saveSettings(configPath,next)){status(L"无法保存设置，请稍后重试。");return;}
    cfg=next;
    auto frontend=slintFrontendPath();
    if(frontend.empty())return;
    auto directory=folderOf(frontend);
    auto arguments=L"--wait-host "+std::to_wstring(GetCurrentProcessId());
    SHELLEXECUTEINFOW request{sizeof(request)};
    request.hwnd=mainWindow;request.lpVerb=L"runas";request.lpFile=frontend.c_str();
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
    if(action=="settings"&&parts.size()==10){
        S fields[7];
        for(int i=0;i<7;i++)if(!slintDecode(parts[i+1],fields[i]))return;
        int index=0;S monitor(parts[9].begin(),parts[9].end());
        SendMessageW(controls[LockRatio],BM_SETCHECK,parts[8]=="1"?BST_CHECKED:BST_UNCHECKED,0);
        sizingFields=true;
        int ids[]={Path,Count,Delay,Width,Height,Opacity,Filter};
        for(int i=0;i<7;i++)set(ids[i],fields[i]);
        sizingFields=false;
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
        if(trayReady||addTray()){slintPanelVisible=false;slintWrite("HIDE");}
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
static DWORD WINAPI slintInput(void* owner){
    auto window=(HWND)owner;auto input=GetStdHandle(STD_INPUT_HANDLE);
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
                    if(!IsWindow(window))return 0;
                }
                command.clear();tooLong=false;
            }else if(command.size()<140000)command+=buffer[i];
            else tooLong=true;
        }
    }
    PostMessageW(window,WM_CLOSE,0,0);
    return 0;
}

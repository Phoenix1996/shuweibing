// Global shortcuts remain off until explicitly configured.
static const wchar_t* quickNames[]={L"自动排列",L"静音 / 取消静音",L"切换下一个窗口"};
static int quickIds[3]{};
static void slintWrite(std::string);
static bool systemDark(){
    DWORD light=1,n=sizeof(light);
    return RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&n)==ERROR_SUCCESS&&!light;
}
static void syncTheme(){
    slintWrite(cfg.theme==2||(!cfg.theme&&systemDark())?"THEME\t1":"THEME\t0");
}
static void cycleClient(){
    static Target last;
    refresh();auto rows=selected();
    rows.erase(std::remove_if(rows.begin(),rows.end(),[](const Target& t){return !IsWindowVisible(t.hwnd);}),rows.end());
    if(rows.empty()){status(L"请先选中可见的客户端。");return;}
    HWND current=GetForegroundWindow();size_t next=0;
    for(size_t i=0;i<rows.size();i++){
        if(rows[i].hwnd==current){next=(i+1)%rows.size();break;}
        if(rows[i].hwnd==last.hwnd&&rows[i].born==last.born)next=(i+1)%rows.size();
    }
    auto t=rows[next];if(!valid(t))return;
    if(IsIconic(t.hwnd))ShowWindowAsync(t.hwnd,SW_RESTORE);
    if(SetForegroundWindow(t.hwnd)){last=t;status(L"已切换到 "+t.title);}
    else status(L"系统暂未允许切换到此客户端。");
}
static void quickAction(int id){
    if(bossActive||bossBusy||bossDialog||!id)return;
    if(quickIds[0]==id)operate(Arrange);
    if(quickIds[1]==id)changeAudio();
    if(quickIds[2]==id)cycleClient();
}
static void releaseShortcuts(){
    for(auto& id:quickIds)if(id){UnregisterHotKey(mainWindow,id);id=0;}
}
static S bindShortcut(int i,int chord,bool save){
    int key=LOBYTE(chord),mods=HIBYTE(chord);
    if(chord&&!validBossKey(key,mods))return L"请选择 Ctrl 或 Alt 组合键，或 F1 至 F11。";
    if(quickIds[i]&&cfg.shortcuts[i]==chord)return {};
    int base=3100+i*2,id=quickIds[i]==base?base+1:base;
    for(int j=0;j<3;j++)if(j!=i&&chord&&cfg.shortcuts[j]==chord)return L"已用于另一项操作，原快捷键继续有效。";
    if(chord&&cfg.bossEnabled&&cfg.bossKey==key&&cfg.bossMods==mods)return L"与老板键冲突，原快捷键继续有效。";
    if(chord&&!RegisterHotKey(mainWindow,id,mods|MOD_NOREPEAT,key))return L"快捷键已被占用，原快捷键继续有效。";
    auto next=cfg;next.shortcuts[i]=chord;
    if(save&&!saveSettings(configPath,next)){
        if(chord)UnregisterHotKey(mainWindow,id);
        return L"无法保存，原快捷键继续有效。";
    }
    if(quickIds[i])UnregisterHotKey(mainWindow,quickIds[i]);
    quickIds[i]=chord?id:0;cfg=next;return {};
}
static void registerShortcuts(){
    for(int i=0;i<3;i++)if(cfg.shortcuts[i]&&!bindShortcut(i,cfg.shortcuts[i],false).empty())
        status(S(quickNames[i])+L" 快捷键不可用，请在工具中重新设置。");
}
static INT_PTR CALLBACK quickProc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        bossDialog=w;SetWindowLongPtrW(w,DWLP_USER,lp);
        SetWindowTextW(w,(S(quickNames[lp])+L" · 快捷键").c_str());
        auto c=cfg.shortcuts[lp];
        if(c)SendDlgItemMessageW(w,IDC_BOSS_CHORD,HKM_SETHOTKEY,hotkeyControlValue(LOBYTE(c),HIBYTE(c)),0);
        return TRUE;
    }
    if(msg==WM_DESTROY)bossDialog=nullptr;
    if(msg!=WM_COMMAND)return FALSE;
    int id=LOWORD(wp);
    if(id==IDCANCEL){EndDialog(w,IDCANCEL);return TRUE;}
    if(id!=IDOK&&id!=IDC_BOSS_DISABLE)return FALSE;
    WORD raw=(WORD)SendDlgItemMessageW(w,IDC_BOSS_CHORD,HKM_GETHOTKEY,0,0);
    if(id==IDOK&&!LOBYTE(raw)){SetDlgItemTextW(w,IDC_BOSS_MESSAGE,L"请先按下新的快捷键。");return TRUE;}
    auto message=bindShortcut((int)GetWindowLongPtrW(w,DWLP_USER),id==IDOK?MAKEWORD(LOBYTE(raw),hotkeyModifiers(raw)):0,true);
    if(message.empty())EndDialog(w,IDOK);else SetDlgItemTextW(w,IDC_BOSS_MESSAGE,message.c_str());
    return TRUE;
}
static void toolsMenu(){
    persist();
    HMENU menu=CreatePopupMenu();
    AppendMenuW(menu,MF_STRING,1,L"迷你悬浮面板");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    const wchar_t* modes[]={L"跟随系统",L"浅色模式",L"深色模式"};
    for(int i=0;i<3;i++)AppendMenuW(menu,MF_STRING|(cfg.theme==i?MF_CHECKED:0),10+i,modes[i]);
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    for(int i=0;i<3;i++){
        int c=cfg.shortcuts[i];
        S label=S(quickNames[i])+L"\t"+(quickIds[i]?hotkeyName(LOBYTE(c),HIBYTE(c)):L"设置快捷键…");
        AppendMenuW(menu,MF_STRING,20+i,label.c_str());
    }
    int id=popup(menu);
    if(id==1)slintWrite("MINI\t1");
    if(id>=10&&id<=12){cfg.theme=id-10;syncTheme();persist();}
    if(id>=20&&id<=22)
        DialogBoxParamW(instance,MAKEINTRESOURCEW(IDD_BOSS_SETTINGS),dialogOwner(),quickProc,id-20);
}

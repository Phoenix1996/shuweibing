// Global shortcuts remain off until explicitly configured.
static const wchar_t* quickNames[]={L"自动排列",L"静音 / 取消静音",L"切换下一个窗口"};
static int quickIds[3]{};
static void slintWrite(std::string);
static void syncTheme(){
    dialogTheme::select(cfg.theme,systemDark());
    if(help::window){
        dialogTheme::frame(help::window);
        RedrawWindow(help::window,nullptr,nullptr,RDW_ERASE|RDW_INVALIDATE|RDW_ALLCHILDREN);
    }
    slintWrite(cfg.theme==3?"THEME\t3":cfg.theme==2||(!cfg.theme&&systemDark())?"THEME\t1":"THEME\t0");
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
        dialogTheme::style(w);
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
static void optionState(){
    auto state=[](int x){return x?L"开":L"关";};
    slintWrite("PREFS\t"+std::to_string(cfg.theme)+"\t"+std::to_string(cfg.smart+cfg.alerts*2+cfg.snap*4));
    slintEvent("OPTIONS",S(L"智能静音 ")+state(cfg.smart)+L"     ·     退出提醒 "+state(cfg.alerts)+L"     ·     吸附 "+state(cfg.snap)+
        L"     ·     靠边收起 "+state(cfg.edge)+L"     ·     悬浮不透明度 "+std::to_wstring(cfg.miniAlpha)+L"%");
}
static void transferConfig(int id){
    Settings next;
    if(id!=42){
        wchar_t file[MAX_PATH]=L"鼠卫兵配置.swb";
        OPENFILENAMEW of{sizeof(of)};of.hwndOwner=dialogOwner();of.lpstrFile=file;of.nMaxFile=MAX_PATH;
        of.lpstrDefExt=L"swb";of.lpstrFilter=L"鼠卫兵当前设置\0*.swb\0\0";
        of.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(id==40?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
        if(id==40){
            if(!collect(next)||!GetSaveFileNameW(&of))return;
            auto b=encode(next);status(atomicWrite(file,b.data(),b.size())?L"已导出当前设置，不包含其他方案和布局。":L"导出失败。");return;
        }
        if(!GetOpenFileNameW(&of))return;
        std::vector<unsigned char> data;
        if(!readBytes(file,data)||!decode(data,next)){status(L"配置无效，保留原设置。");return;}
    }
    S prompt=id==42?L"恢复默认设置？已存方案保留。":L"导入当前设置？请确认游戏路径可信：\n"+next.path;
    if(promptBox(dialogOwner(),prompt.c_str(),L"鼠卫兵",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
    next.wednesdayReminder=cfg.wednesdayReminder;next.wednesdayFillDay=cfg.wednesdayFillDay;
    next.profile=0;next.profileName.clear();next.restoreLayout=false;next.setupComplete=true;
    if(!saveSettings(configPath,next)){status(L"保存失败。");return;}
    releaseShortcuts();registerBoss(false,0,0,false);cfg=next;
    sizingFields=true;
    set(Path,cfg.path);set(Filter,cfg.filter);set(Count,std::to_wstring(cfg.count));set(Delay,std::to_wstring(cfg.delay));
    set(Width,std::to_wstring(cfg.width));set(Height,std::to_wstring(cfg.height));set(Opacity,std::to_wstring(cfg.opacity));
    SendMessageW(controls[LockRatio],BM_SETCHECK,cfg.lockRatio?BST_CHECKED:BST_UNCHECKED,0);
    sizingFields=false;screens();refresh();slintSettings();desktopSetup();
    status(L"设置已更新。");
    if(cfg.bossEnabled)registerBoss(true,cfg.bossKey,cfg.bossMods);
    registerShortcuts();
}
static void toolsMenu(int id){
    persist();
    if(id==14){miniActive=true;slintWrite("MINI\t1");desktopSetup();}
    if(id>=10&&id<=13){cfg.theme=id-10;syncTheme();persist();}
    if(id>=20&&id<=22)DialogBoxParamW(instance,MAKEINTRESOURCEW(IDD_BOSS_SETTINGS),dialogOwner(),quickProc,id-20);
    if(id>=30&&id<=32){
        int* flags[]={&cfg.smart,&cfg.alerts,&cfg.snap};
        *flags[id-30]=!*flags[id-30];persist();desktopSetup();
    }
    if(id==33)undoLast();
    if(id>=40&&id<=42)transferConfig(id);
    if(id==43){
        HMENU menu=CreatePopupMenu();
        for(int n:{55,75,90,100})AppendMenuW(menu,MF_STRING|(cfg.miniAlpha==n?MF_CHECKED:0),n,(L"不透明度 "+std::to_wstring(n)+L"%").c_str());
        AppendMenuW(menu,MF_STRING|(cfg.edge?MF_CHECKED:0),1,L"左右靠边自动收起");
        int choice=popup(menu);if(choice==1)cfg.edge=!cfg.edge;else if(choice)cfg.miniAlpha=choice;
        persist();
    }
    optionState();
}

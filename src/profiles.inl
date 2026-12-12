// Commands are dispatched on the manager thread. Never persist process handles.
struct NameEdit {S title,value;};
static INT_PTR CALLBACK nameProc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        auto data=(NameEdit*)lp;SetWindowLongPtrW(w,DWLP_USER,lp);
        SetWindowTextW(w,data->title.c_str());SendDlgItemMessageW(w,210,EM_SETLIMITTEXT,24,0);
        SetDlgItemTextW(w,210,data->value.c_str());return TRUE;
    }
    if(msg==WM_COMMAND&&(LOWORD(wp)==IDOK||LOWORD(wp)==IDCANCEL)){
        if(LOWORD(wp)==IDOK){
            auto data=(NameEdit*)GetWindowLongPtrW(w,DWLP_USER);
            data->value=clean(text(GetDlgItem(w,210)));
        }
        EndDialog(w,LOWORD(wp));return TRUE;
    }
    return FALSE;
}
static bool editName(const S& title,S& name){
    NameEdit edit{title,name};
    if(DialogBoxParamW(instance,MAKEINTRESOURCEW(108),dialogOwner(),nameProc,(LPARAM)&edit)!=IDOK)return false;
    name=edit.value;return true;
}
static int popup(HMENU menu){
    POINT p{};GetCursorPos(&p);SetForegroundWindow(mainWindow);
    int id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,mainWindow,nullptr);
    DestroyMenu(menu);PostMessageW(mainWindow,WM_NULL,0,0);return id;
}
static std::map<std::pair<DWORD,uint64_t>,S> notes;
static S rowTitle(int i){
    auto& t=targets[i];auto it=notes.find({t.pid,t.born});
    return std::to_wstring(i+1)+L" · "+(it==notes.end()?t.title:it->second);
}
static void rowMenu(Target t,int index){
    HMENU menu=CreatePopupMenu();
    bool top=(GetWindowLongPtrW(t.hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;
    AppendMenuW(menu,MF_STRING,1,L"修改备注…");
    AppendMenuW(menu,MF_STRING,2,top?L"取消置顶":L"置顶窗口");
    AppendMenuW(menu,MF_STRING,3,IsWindowVisible(t.hwnd)?L"隐藏窗口":L"显示窗口");
    AppendMenuW(menu,MF_STRING,4,L"静音 / 取消静音");
    AppendMenuW(menu,MF_STRING,5,(L"应用不透明度 "+value(Opacity)+L"%").c_str());
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    if(index<20){
        HMENU screens=CreatePopupMenu();
        AppendMenuW(screens,MF_STRING|(cfg.destinations[index]?0:MF_CHECKED),100,L"跟随主面板");
        for(int j=0;j<(int)monitors.size();j++)
            AppendMenuW(screens,MF_STRING|(cfg.destinations[index]==j+1?MF_CHECKED:0),101+j,monitors[j].name.c_str());
        AppendMenuW(menu,MF_POPUP,(UINT_PTR)screens,(L"第 "+std::to_wstring(index+1)+L" 个客户端的目标屏幕").c_str());
    }
    AppendMenuW(menu,MF_STRING,6,L"关闭此窗口…");
    int choice=popup(menu);
    if(!choice)return;
    if(!valid(t)||index>=(int)targets.size()||targets[index].hwnd!=t.hwnd){status(L"列表已变化，请重试。");return;}
    if(choice>=100&&choice<=100+(int)monitors.size()&&index<20){
        cfg.destinations[index]=choice-100;
        status(L"目标屏幕将在自动排列或下次启动时生效。");persist();return;
    }
    if(choice==1){
        auto key=std::make_pair(t.pid,t.born);S note=notes.count(key)?notes[key]:S();
        if(editName(L"窗口备注 · 留空恢复标题",note)&&valid(t)){
            if(note.empty())notes.erase(key);else notes[key]=note;
            slintRows();
        }
    }else if(choice==2){
        bool ok=SetWindowPos(t.hwnd,top?HWND_NOTOPMOST:HWND_TOPMOST,0,0,0,0,
            SWP_NOSIZE|SWP_NOMOVE|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS);
        status(ok?L"已发送置顶状态变更请求。":L"置顶失败，请检查权限。");
    }else if(choice==3)operate(IsWindowVisible(t.hwnd)?Hide:Show,&t);
    else if(choice==4){
        auto result=audio::change([&](DWORD pid){return pid==t.pid&&valid(t);},true);
        status(result.changed?L"已调整此客户端静音状态。":L"未找到可单独控制的音频会话。");
    }else if(choice==5)operate(Alpha,&t);
    else if(choice==6&&closingWindows.empty()){
        S prompt=L"确认正常关闭 "+rowTitle(index)+L"？\n将自动确认游戏退出提示，未保存的进度可能丢失。";
        if(MessageBoxW(dialogOwner(),prompt.c_str(),L"鼠卫兵 · 关闭窗口",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES
            &&valid(t)&&closingWindows.empty()){
            stopArrangement();stopStartup();beginClose({t});
        }
    }
}
static void fitWindows(){
    if(!arrangement.rows.empty())return;
    refresh();auto rows=selected();Settings c;if(!collect(c))return;
    if(rows.empty()||!c.screen||c.screen>(int)monitors.size()){status(L"请先选择窗口和屏幕。");return;}
    auto screen=monitors[c.screen-1];
    int lo=160,hi=7680,best=0,height=0;
    while(lo<=hi){
        int w=(lo+hi)/2,h=c.lockRatio?gameHeight(w):pairedDimension(w,c.width,c.height);
        if(h<90){lo=w+1;continue;}
        std::vector<SIZE> sizes;
        for(auto& t:rows)sizes.push_back(outerSize(t,w,h));
        if(h<=4320&&stackRight(sizes,screen.work).size()==rows.size()){
            best=w;height=h;lo=w+1;
        }else hi=w-1;
    }
    if(!best){status(L"当前比例无法完整放入屏幕，请减少窗口数量。");return;}
    if(!beginArrangement(rows,screen.handle,best,height))return;
    set(Width,std::to_wstring(best));set(Height,std::to_wstring(height));persist();slintSettings();
}
static S slotFile(int slot){return configDir+L"\\profile-"+std::to_wstring(slot)+L".dat";}
static S layoutPath(){return configDir+L"\\layout-"+std::to_wstring(cfg.profile)+L".dat";}
struct Position {RECT frame;uint64_t image;};
static uint64_t imageKey(const Target& t){auto name=lower(t.process);return hash(name.data(),name.size()*sizeof(wchar_t));}
static bool onScreen(const RECT& frame){
    if(frame.left>=frame.right||frame.top>=frame.bottom)return false;
    for(auto& m:monitors){
        auto w=m.work;
        if(frame.left>=w.left-16&&frame.right<=w.right+16&&frame.top>=w.top-16&&frame.bottom<=w.bottom+16
           &&frame.right-frame.left>=160&&frame.bottom-frame.top>=90)return true;
    }
    return false;
}
static void rememberPositions(){
    refresh();auto rows=selected();std::vector<Position> savedLayout;
    if(rows.empty()){status(L"请先选择窗口。");return;}
    for(auto& t:rows){
        RECT r{};
        if(!valid(t)||IsIconic(t.hwnd)||IsZoomed(t.hwnd)||!GetWindowRect(t.hwnd,&r)||!onScreen(r)){
            status(L"请将所有选中窗口还原并放入屏幕范围后重试。");return;
        }
        savedLayout.push_back({r,imageKey(t)});
    }
    auto n=savedLayout.size()*sizeof(Position);
    std::vector<unsigned char> bytes(n+8);uint64_t check=hash(savedLayout.data(),n);
    memcpy(bytes.data(),&check,8);memcpy(bytes.data()+8,savedLayout.data(),n);
    if(!atomicWrite(layoutPath(),bytes.data(),bytes.size())){status(L"布局保存失败。");return;}
    cfg.restoreLayout=true;status(L"已记住选中窗口的位置和大小，启动后按顺序恢复。");persist();
}
static bool restorePositions(bool automatic){
    if(!automatic)refresh();
    auto rows=selected();std::vector<unsigned char> bytes;
    if(rows.empty()||!readBytes(layoutPath(),bytes)||bytes.size()!=8+sizeof(Position)*rows.size())return false;
    uint64_t check;memcpy(&check,bytes.data(),8);
    if(hash(bytes.data()+8,bytes.size()-8)!=check)return false;
    std::vector<Position> positions(rows.size());memcpy(positions.data(),bytes.data()+8,bytes.size()-8);
    for(size_t i=0;i<rows.size();i++){
        auto& t=rows[i];auto& pos=positions[i];
        if(!valid(t)||pos.image!=imageKey(t)||!onScreen(pos.frame))return false;
    }
    stopArrangement();int done=0;
    for(size_t i=0;i<rows.size();i++){
        auto& t=rows[i];auto r=positions[i].frame;if(!valid(t))continue;
        if(IsIconic(t.hwnd)||IsZoomed(t.hwnd))ShowWindowAsync(t.hwnd,SW_RESTORE);
        if(SetWindowPos(t.hwnd,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,
            SWP_NOZORDER|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS))done++;
    }
    report(L"已发送布局恢复请求",done,(int)rows.size());SetTimer(mainWindow,3,350,nullptr);return true;
}
static void profileMenu(){
    HMENU menu=CreatePopupMenu(),save=CreatePopupMenu();
    Settings slots[6];int source;
    for(int i=1;i<=5;i++){
        bool exists=loadSettings(slotFile(i),slots[i],source);
        S name=std::to_wstring(i)+L" · "+(exists?slots[i].profileName:L"空方案");
        AppendMenuW(menu,MF_STRING|(exists?0:MF_GRAYED)|(cfg.profile==i?MF_CHECKED:0),i,name.c_str());
        AppendMenuW(save,MF_STRING,10+i,name.c_str());
    }
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)save,L"保存当前设置到");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING,21,L"记住选中窗口布局");
    AppendMenuW(menu,MF_STRING,22,L"恢复选中窗口布局");
    AppendMenuW(menu,MF_STRING|(cfg.restoreLayout?MF_CHECKED:0),23,L"启动后恢复布局");
    int id=popup(menu);if(!id)return;
    if(id==21){rememberPositions();return;}
    if(id==22){if(!restorePositions(false))status(L"没有匹配的布局，请检查窗口数量、顺序和屏幕范围。");return;}
    if(id==23){
        if(!cfg.restoreLayout&&!fileExists(layoutPath())){status(L"请先记住选中窗口布局。");return;}
        cfg.restoreLayout=!cfg.restoreLayout;persist();return;
    }
    Settings next;
    if(id>10&&id<=15){
        int slot=id-10;
        if(!collect(next))return;
        S name=slots[slot].profileName;
        if(name.empty())name=std::to_wstring(next.count)+L" 开";
        if(!editName(L"保存方案 "+std::to_wstring(slot)+L" · 覆盖该位置",name)||name.empty())return;
        if(slot!=cfg.profile)next.restoreLayout=false;
        next.profile=slot;next.profileName=name;
        if(!saveSettings(slotFile(slot),next)){status(L"方案保存失败。");return;}
    }else if(id>=1&&id<=5){
        next=slots[id];next.profile=id;
        next.bossEnabled=cfg.bossEnabled;next.bossKey=cfg.bossKey;next.bossMods=cfg.bossMods;
        next.wednesdayReminder=cfg.wednesdayReminder;next.wednesdayFillDay=cfg.wednesdayFillDay;
        next.theme=cfg.theme;
        for(int i=0;i<3;i++)next.shortcuts[i]=cfg.shortcuts[i];
        next.autoUpdates=cfg.autoUpdates;next.setupComplete=cfg.setupComplete;
        sizingFields=true;
        set(Path,next.path);set(Filter,next.filter);set(Width,std::to_wstring(next.width));set(Height,std::to_wstring(next.height));
        set(Count,std::to_wstring(next.count));set(Delay,std::to_wstring(next.delay));set(Opacity,std::to_wstring(next.opacity));
        SendMessageW(controls[LockRatio],BM_SETCHECK,next.lockRatio?BST_CHECKED:BST_UNCHECKED,0);
        sizingFields=false;
    }else return;
    cfg=next;screens();refresh();slintSettings();status(L"已选用方案 · "+cfg.profileName);persist();
}

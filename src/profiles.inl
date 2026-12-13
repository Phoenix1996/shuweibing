// Commands are dispatched on the manager thread. Never persist process handles.
struct NameEdit {S title,value;};
static INT_PTR CALLBACK nameProc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        dialogTheme::style(w);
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
// Keep native menu navigation, commands and submenus; paint only our own entries.
struct MenuEntry { S label; bool separator; int dpi; };
static bool measurePopup(MEASUREITEMSTRUCT& item){
    if(item.CtlType!=ODT_MENU||!item.itemData)return false;
    auto& entry=*(MenuEntry*)item.itemData;
    HDC dc=GetDC(mainWindow);auto old=SelectObject(dc,bodyFont);
    SIZE size{};GetTextExtentPoint32W(dc,entry.label.c_str(),(int)entry.label.size(),&size);
    SelectObject(dc,old);ReleaseDC(mainWindow,dc);
    item.itemWidth=size.cx+MulDiv(38,entry.dpi,96);
    item.itemHeight=MulDiv(entry.separator?9:32,entry.dpi,96);
    return true;
}
static bool drawPopup(DRAWITEMSTRUCT& item){
    if(item.CtlType!=ODT_MENU||!item.itemData)return false;
    auto& entry=*(MenuEntry*)item.itemData;
    auto dc=item.hDC;int saved=SaveDC(dc);RECT r=item.rcItem;
    int pad=MulDiv(8,entry.dpi,96);
    bool disabled=item.itemState&(ODS_DISABLED|ODS_GRAYED);
    FillRect(dc,&r,(HBRUSH)dialogTheme::brush(dc,dialogTheme::Paper));
    if(entry.separator){
        r.top=(r.top+r.bottom)/2;r.bottom=r.top+1;InflateRect(&r,-pad,0);
        FillRect(dc,&r,(HBRUSH)dialogTheme::brush(dc,dialogTheme::Line));
    }else{
        if((item.itemState&ODS_SELECTED)&&!disabled){
            RECT hover=r;InflateRect(&hover,-3,-1);
            ui::rounded(dc,hover,dialogTheme::Tint,dialogTheme::Tint,6);
        }
        SelectObject(dc,bodyFont);SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,disabled?GetSysColor(COLOR_GRAYTEXT):dialogTheme::Ink);
        r.left+=pad;
        if(item.itemState&ODS_CHECKED)DrawTextW(dc,L"✓",1,&r,DT_SINGLELINE|DT_VCENTER);
        r.left+=2*pad;
        DrawTextW(dc,entry.label.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
    }
    RestoreDC(dc,saved);return true;
}
static void themeMenu(HMENU menu,std::map<std::pair<HMENU,int>,MenuEntry>& entries,HBRUSH paper){
    MENUINFO info{sizeof(info)};info.fMask=MIM_BACKGROUND;info.hbrBack=paper;SetMenuInfo(menu,&info);
    for(int i=0;i<GetMenuItemCount(menu);i++){
        MENUITEMINFOW item{sizeof(item)};
        item.fMask=MIIM_FTYPE|MIIM_SUBMENU;
        if(!GetMenuItemInfoW(menu,i,TRUE,&item))continue;
        if(item.hSubMenu)themeMenu(item.hSubMenu,entries,paper);
        wchar_t label[1024]{};GetMenuStringW(menu,i,label,ARRAYSIZE(label),MF_BYPOSITION);
        auto& entry=entries[{menu,i}];entry={label,(item.fType&MFT_SEPARATOR)!=0,dpi};
        item.fMask=MIIM_FTYPE|MIIM_DATA;item.fType|=MFT_OWNERDRAW;item.dwItemData=(ULONG_PTR)&entry;
        SetMenuItemInfoW(menu,i,TRUE,&item);
    }
}
static int popup(HMENU menu){
    std::map<std::pair<HMENU,int>,MenuEntry> entries;
    auto paper=CreateSolidBrush(dialogTheme::Paper);
    if(slintHost)themeMenu(menu,entries,paper);
    POINT p{};GetCursorPos(&p);SetForegroundWindow(mainWindow);
    int id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,mainWindow,nullptr);
    DestroyMenu(menu);DeleteObject(paper);PostMessageW(mainWindow,WM_NULL,0,0);return id;
}
static std::map<std::pair<DWORD,uint64_t>,S> notes;
static S rowTitle(int i){
    auto& t=targets[i];auto it=notes.find({t.pid,t.born});
    return std::to_wstring(i+1)+L" · "+(it!=notes.end()?it->second:i<20&&!cfg.aliases[i].empty()?cfg.aliases[i]:t.title);
}
static void renameWindow(const Target&,int);
static void rowMenu(Target t,int index){
    HMENU menu=CreatePopupMenu();
    bool top=(GetWindowLongPtrW(t.hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;
    AppendMenuW(menu,MF_STRING,1,L"修改备注…");
    AppendMenuW(menu,MF_STRING,7,L"将备注用作窗口标题 / 恢复");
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
        cfg.devices[index]=choice==100?S():monitors[choice-101].device;
        status(L"目标屏幕将在自动排列或下次启动时生效。");persist();return;
    }
    if(choice==7){renameWindow(t,index);return;}
    if(choice==1){
        auto key=std::make_pair(t.pid,t.born);S note=notes.count(key)?notes[key]:index<20?cfg.aliases[index]:S();
        if(editName(L"窗口备注 · 留空恢复标题",note)&&valid(t)){
            if(index<20){cfg.aliases[index]=note;persist();}
            else if(note.empty())notes.erase(key);else notes[key]=note;
            slintRows();
        }
    }else if(choice==2){
        bool ok=SetWindowPos(t.hwnd,top?HWND_NOTOPMOST:HWND_TOPMOST,0,0,0,0,
            SWP_NOSIZE|SWP_NOMOVE|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS);
        SetTimer(mainWindow,3,350,nullptr);
        status(ok?L"已发送置顶状态变更请求。":L"置顶失败，请检查权限。");
    }else if(choice==3)operate(IsWindowVisible(t.hwnd)?Hide:Show,&t);
    else if(choice==4){
        auto result=audio::change([&](DWORD pid){return pid==t.pid&&valid(t);},true);
        refresh();
        status(result.changed?L"已调整此客户端静音状态。":L"未找到可单独控制的音频会话。");
    }else if(choice==5)operate(Alpha,&t);
    else if(choice==6&&closingWindows.empty()){
        S prompt=L"确认正常关闭 "+rowTitle(index)+L"？\n将自动确认游戏退出提示，未保存的进度可能丢失。";
        if(promptBox(dialogOwner(),prompt.c_str(),L"鼠卫兵 · 关闭窗口",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES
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
    status(L"正在临时适配屏幕，原设定宽高保留。");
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
    stopArrangement();rememberUndo(rows);int done=0;
    for(size_t i=0;i<rows.size();i++){
        auto& t=rows[i];auto r=positions[i].frame;if(!valid(t))continue;
        if(IsIconic(t.hwnd)||IsZoomed(t.hwnd))ShowWindowAsync(t.hwnd,SW_RESTORE);
        if(SetWindowPos(t.hwnd,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,
            SWP_NOZORDER|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS))done++;
    }
    report(L"已发送布局恢复请求",done,(int)rows.size());SetTimer(mainWindow,3,350,nullptr);return true;
}
static void slintWrite(std::string);
static std::string slintEncode(const S&);
static void slotList(){
    std::string line="SLOTS";
    for(int i=1;i<=5;i++){
        Settings item;int source;
        S label=std::to_wstring(i)+L"    ";
        if(loadSettings(slotFile(i),item,source))
            label+=item.profileName+L"   ·   "+std::to_wstring(item.count)+L" 开   "+std::to_wstring(item.width)+L" × "+std::to_wstring(item.height);
        else label+=L"空方案";
        line+="\t"+slintEncode(label);
    }
    slintWrite(line);
}
static void makeShortcut(int slot){
    wchar_t path[MAX_PATH]{},desktop[MAX_PATH]{};
    if(GetModuleFileNameW(nullptr,path,MAX_PATH)>=MAX_PATH||
       FAILED(SHGetFolderPathW(nullptr,CSIDL_DESKTOPDIRECTORY,nullptr,0,desktop)))return;
    S link=S(desktop)+L"\\鼠卫兵 - 方案 "+std::to_wstring(slot)+L".lnk";
    if(fileExists(link)&&promptBox(dialogOwner(),L"替换桌面同名快捷方式？",L"鼠卫兵",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
    IShellLinkW* shell=nullptr;IPersistFile* file=nullptr;bool ok=false;
    if(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_IShellLinkW,(void**)&shell))){
        if(SUCCEEDED(shell->SetPath(path))&&SUCCEEDED(shell->SetArguments((L"--plan "+std::to_wstring(slot)).c_str()))&&
           SUCCEEDED(shell->QueryInterface(IID_IPersistFile,(void**)&file))){
            ok=SUCCEEDED(file->Save(link.c_str(),TRUE));file->Release();
        }
        shell->Release();
    }
    status(ok?L"已生成桌面快捷方式，打开时确认启动。":L"无法创建快捷方式。");
}
static void manageSlot(int i){
    Settings item;int source;
    if(!loadSettings(slotFile(i),item,source)){status(L"请先存入方案。");return;}
    HMENU menu=CreatePopupMenu();
    AppendMenuW(menu,MF_STRING,1,L"重命名…");
    AppendMenuW(menu,MF_STRING,2,L"复制到空位");
    AppendMenuW(menu,MF_STRING,3,L"创建桌面快捷方式");
    AppendMenuW(menu,MF_STRING,4,L"删除方案…");
    int id=popup(menu);
    if(id==3){makeShortcut(i);return;}
    if(id==4){
        if(promptBox(dialogOwner(),L"确认删除此方案和对应的布局？",item.profileName.c_str(),MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
        S path=slotFile(i);
        for(auto& f:std::vector<S>{path+L".bak",path,configDir+L"\\layout-"+std::to_wstring(i)+L".dat"})
            if(fileExists(f)&&!DeleteFileW(f.c_str())){status(L"删除失败，请检查权限。");return;}
        if(cfg.profile==i){cfg.profile=0;cfg.profileName.clear();cfg.restoreLayout=false;persist();slintSettings();}
        status(L"已删除方案。");return;
    }
    if(id==1){
        if(!editName(L"重命名方案",item.profileName)||item.profileName.empty())return;
    }else if(id==2){
        for(i=1;i<=5;i++)if(!fileExists(slotFile(i))&&!fileExists(slotFile(i)+L".bak"))break;
        if(i>5){status(L"五个位置都已使用。");return;}
        item.profile=i;item.profileName=item.profileName.substr(0,20)+L" 副本";item.restoreLayout=false;
    }else return;
    if(!saveSettings(slotFile(i),item)){status(L"方案保存失败。");return;}
    if(cfg.profile==i){cfg.profileName=item.profileName;persist();slintSettings();}
    status(L"已保存 "+item.profileName);
}
static void profileMenu(int id){
    Settings slots[6];bool validSlot[6]{};int source;
    for(int i=1;i<=5;i++)validSlot[i]=loadSettings(slotFile(i),slots[i],source);
    if(id==21){rememberPositions();return;}
    if(id==22){if(!restorePositions(false))status(L"没有匹配的布局，请检查窗口数量、顺序和屏幕范围。");return;}
    if(id==23){
        if(!cfg.restoreLayout&&!fileExists(layoutPath())){status(L"请先记住选中窗口布局。");return;}
        cfg.restoreLayout=!cfg.restoreLayout;persist();status(cfg.restoreLayout?L"已启用自动恢复布局。":L"已停用自动恢复布局。");return;
    }
    if(id==24){undoLast();return;}
    if(id>=31&&id<=35){manageSlot(id-30);return;}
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
        if(!validSlot[id]){status(L"空方案，请先点存入。");return;}
        next=slots[id];next.profile=id;
        next.bossEnabled=cfg.bossEnabled;next.bossKey=cfg.bossKey;next.bossMods=cfg.bossMods;
        next.wednesdayReminder=cfg.wednesdayReminder;next.wednesdayFillDay=cfg.wednesdayFillDay;
        next.theme=cfg.theme;next.smart=cfg.smart;next.alerts=cfg.alerts;next.snap=cfg.snap;next.edge=cfg.edge;next.miniAlpha=cfg.miniAlpha;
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

// Desktop features run only in the manager, on its window thread.
static HWND previewWindow;
static HTHUMBNAIL thumbnail;
static Target previewSource;
static HWINEVENTHOOK moveHook;
static bool miniActive=false,docked=false;
static RECT expandedMini{};
static std::map<HWND,Target> originalTitles;
static void unpeek(){
    if(thumbnail)DwmUnregisterThumbnail(thumbnail);
    if(previewWindow)DestroyWindow(previewWindow);
    thumbnail=nullptr;previewWindow=nullptr;
}
static void peek(const Target& t){
    unpeek();
    if(!valid(t)||!IsWindowVisible(t.hwnd))return;
    POINT point;GetCursorPos(&point);
    MONITORINFO mi{sizeof(mi)};if(!GetMonitorInfoW(MonitorFromPoint(point,MONITOR_DEFAULTTONEAREST),&mi))return;
    int width=px(272),height=px(156);
    int x=std::max<int>(mi.rcWork.left,std::min<int>(point.x,mi.rcWork.right-width));
    int y=point.y-height-16>=mi.rcWork.top?point.y-height-16:point.y+16;
    previewWindow=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_NOACTIVATE,L"STATIC",L"",WS_POPUP|SS_BLACKRECT,
        x,y,width,height,nullptr,nullptr,instance,nullptr);
    if(!previewWindow||FAILED(DwmRegisterThumbnail(previewWindow,t.hwnd,&thumbnail))){unpeek();return;}
    SIZE size{};
    if(FAILED(DwmQueryThumbnailSourceSize(thumbnail,&size))||!size.cx||!size.cy){unpeek();return;}
    double scale=std::min(double(width)/size.cx,double(height)/size.cy);
    int w=int(size.cx*scale),h=int(size.cy*scale);
    DWM_THUMBNAIL_PROPERTIES props{};
    props.dwFlags=DWM_TNP_RECTDESTINATION|DWM_TNP_VISIBLE;props.fVisible=TRUE;
    props.rcDestination={(width-w)/2,(height-h)/2,(width+w)/2,(height+h)/2};
    if(FAILED(DwmUpdateThumbnailProperties(thumbnail,&props))){unpeek();return;}
    previewSource=t;ShowWindow(previewWindow,SW_SHOWNOACTIVATE);
}
static bool changeTitle(const Target& t,const S& title){
    DWORD_PTR result=0;
    return valid(t)&&SendMessageTimeoutW(t.hwnd,WM_SETTEXT,0,(LPARAM)title.c_str(),SMTO_ABORTIFHUNG|SMTO_BLOCK,350,&result)&&result;
}
static void renameWindow(const Target& t,int index){
    auto old=originalTitles.find(t.hwnd);
    if(old!=originalTitles.end()&&sameClient(t,old->second)){
        if(changeTitle(t,old->second.title)){originalTitles.erase(old);status(L"已恢复原窗口标题。");}
        else status(L"恢复标题失败。");
    }else{
        if(index>=20||cfg.aliases[index].empty()){status(L"请先填写该行备注。");return;}
        Target original=t;original.title=text(t.hwnd);
        if(changeTitle(t,cfg.aliases[index])){originalTitles[t.hwnd]=original;status(L"已设置窗口标题，游戏可能自行刷新标题。");}
        else status(L"窗口未接受标题修改。");
    }
}
static void checkExits(const std::vector<Target>& previous){
    for(auto& t:previous){
        if(valid(t)||expectedExits.erase({t.pid,t.born})||birth(t.pid)==t.born)continue;
        status(L"客户端已退出，若需补开，请使用补齐数量。");
        if(trayReady){
            auto info=tray;info.uFlags=NIF_INFO;info.dwInfoFlags=NIIF_INFO;
            wcscpy_s(info.szInfoTitle,L"客户端已退出");
            wcscpy_s(info.szInfo,L"点击打开鼠卫兵，可按设定数量补齐。");
            Shell_NotifyIconW(NIM_MODIFY,&info);
        }
        break;
    }
}
static void CALLBACK snapEnd(HWINEVENTHOOK,DWORD,HWND w,LONG,LONG,DWORD,DWORD){
    if(!cfg.snap||!arrangement.rows.empty()||!w||IsZoomed(w)||IsIconic(w))return;
    auto rows=selected();
    for(auto& t:rows)if(t.hwnd==w&&valid(t)){
        RECT a{};if(!GetWindowRect(w,&a))return;
        int dx=px(12)+1,dy=dx,limit=dx;
        auto nearestDelta=[](int& best,int v){if(abs(v)<abs(best))best=v;};
        for(auto& other:rows)if(other.hwnd!=w&&IsWindowVisible(other.hwnd)&&!IsIconic(other.hwnd)){
            RECT b{};if(!GetWindowRect(other.hwnd,&b))continue;
            if(a.top<=b.bottom+limit&&a.bottom>=b.top-limit){
                nearestDelta(dx,b.left-a.right);nearestDelta(dx,b.right-a.left);
            }
            if(a.left<=b.right+limit&&a.right>=b.left-limit){
                nearestDelta(dy,b.top-a.bottom);nearestDelta(dy,b.bottom-a.top);
            }
        }
        if((dx!=limit||dy!=limit)&&valid(t))SetWindowPos(w,nullptr,a.left+(dx==limit?0:dx),a.top+(dy==limit?0:dy),
            0,0,SWP_ASYNCWINDOWPOS|SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOSIZE);
    }
}
static void releaseFocusAudio(){audio::focusMute({});}
static void desktopSetup(){
    if(moveHook){UnhookWinEvent(moveHook);moveHook=nullptr;}
    if(cfg.snap)moveHook=SetWinEventHook(EVENT_SYSTEM_MOVESIZEEND,EVENT_SYSTEM_MOVESIZEEND,nullptr,snapEnd,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    if(!cfg.smart)releaseFocusAudio();
    if(cfg.smart||(miniActive&&(cfg.edge||cfg.miniAlpha!=100)))SetTimer(mainWindow,13,350,nullptr);else KillTimer(mainWindow,13);
}
static void undock(){
    if(docked)if(auto w=slintFrontendWindow())SetWindowPos(w,nullptr,expandedMini.left,expandedMini.top,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER);
    docked=false;
}
static void desktopTick(){
    if(cfg.smart){
        HWND front=GetForegroundWindow();auto rows=selected();DWORD active=0;
        for(auto& t:rows)if(t.hwnd==front)active=t.pid;
        if(!active)releaseFocusAudio();
        else audio::focusMute([&](DWORD pid){
            for(auto& t:rows)if(pid==t.pid&&pid!=active&&valid(t))return true;
            return false;
        });
    }
    if(!miniActive)return;
    HWND w=slintFrontendWindow();RECT r{};if(!w||IsIconic(w)||!GetWindowRect(w,&r))return;
    if(cfg.miniAlpha!=100){
        auto ex=GetWindowLongPtrW(w,GWL_EXSTYLE);
        if(!(ex&WS_EX_LAYERED))SetWindowLongPtrW(w,GWL_EXSTYLE,ex|WS_EX_LAYERED);
        BYTE alpha=255;DWORD flags=0;COLORREF color=0;
        if(!GetLayeredWindowAttributes(w,&color,&alpha,&flags)||alpha!=255*cfg.miniAlpha/100)
            SetLayeredWindowAttributes(w,0,(BYTE)(255*cfg.miniAlpha/100),LWA_ALPHA);
    }
    if(!cfg.edge||GetAsyncKeyState(VK_LBUTTON)<0)return;
    POINT pt{};GetCursorPos(&pt);
    if(PtInRect(&r,pt)){undock();return;}
    if(docked)return;
    MONITORINFO mi{sizeof(mi)};if(!GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&mi))return;
    bool left=abs(r.left-mi.rcWork.left)<px(16),right=abs(r.right-mi.rcWork.right)<px(16);
    if(!left&&!right)return;
    expandedMini=r;
    docked=SetWindowPos(w,nullptr,left?mi.rcWork.left+px(12)-(r.right-r.left):mi.rcWork.right-px(12),r.top,
        0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER)!=FALSE;
}
static void normalPanel(){
    if(!miniActive)return;
    undock();miniActive=false;
    if(cfg.miniAlpha!=100)if(HWND w=slintFrontendWindow()){
        SetLayeredWindowAttributes(w,0,255,LWA_ALPHA);
        SetWindowLongPtrW(w,GWL_EXSTYLE,GetWindowLongPtrW(w,GWL_EXSTYLE)&~WS_EX_LAYERED);
    }
    desktopSetup();
}
static void desktopCleanup(){
    unpeek();releaseFocusAudio();if(moveHook)UnhookWinEvent(moveHook);
    for(auto& [w,t]:originalTitles)changeTitle(t,t.title);
}

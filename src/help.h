#pragma once

#include "ui.h"
#include <commctrl.h>
#include <shellapi.h>
#include <string>

namespace help {
struct Card {ui::Symbol icon; const wchar_t* title; const wchar_t* detail;};
struct Topic {const wchar_t* tab; Card cards[3];};
inline constexpr Topic topics[]={
    {L"入门",{{ui::Folder,L"查找游戏",L"点「查找」自动读取路径，也可扫描安装文件夹。"},
              {ui::Play,L"设置数量后启动",L"确认尺寸和数量，点击「启动 / 多开」。间隔在「工具」中设置。"},
              {ui::Shield,L"管理权限",L"如果游戏以管理员身份运行，点底部「管理员启动」。"}}},
    {L"启动与更新",{{ui::Play,L"普通启动",L"按设定数量追加客户端。窗口就绪后会自动排列。"},
                  {ui::Refresh,L"周三先更新，再补齐",L"周三 9 点后选择单客户端更新。完成后再点启动。\r\n已有 1 个 + 目标 2 个 → 只启动 1 个。"},
                  {ui::Info,L"取消等待",L"按 Esc 停止剩余启动及等待，已启动的客户端继续运行。"}}},
    {L"尺寸与排列",{{ui::Window,L"设定客户端尺寸",L"默认锁定 16:9。取消勾选后可分别填写宽、高。"},
                  {ui::Arrange,L"自动排列",L"选好屏幕后点击「自动排列」。窗口从右上向下排，排满向左。"},
                  {ui::Monitor,L"尺寸没有生效",L"切换游戏到窗口模式，或尝试较小的宽高。"}}},
    {L"窗口与老板键",{{ui::Window,L"选择要操作的窗口",L"展开「窗口选择 / 高级设置」，在表格中勾选目标，点「更多」单独操作。"},
                    {ui::Hide,L"一键隐藏和恢复",L"默认 Ctrl + Alt + H。再按一次恢复同一批窗口。快捷键可在设置中修改。"},
                    {ui::Info,L"批量关闭",L"先选择关闭选中、仅留首个或关闭全部，再确认。请先保存游戏进度。"}}},
    {L"声音",{{ui::Sound,L"逐个调整音量",L"点对应行的「音量 %」，填写 0–100，再点同一行「应用」。"},
              {ui::Window,L"快速静音",L"勾选目标窗口，再点主面板「静音 / 取消静音」。"},
              {ui::Info,L"无法读取独立音量",L"先让游戏播放声音，再点刷新。共享会话可在游戏内调节。"}}},
    {L"托盘与关于",{{ui::Monitor,L"收起到托盘",L"点「后台」或最小化。双击托盘图标恢复面板。"},
                  {ui::Refresh,L"检查软件更新",L"从「关于 · 更新」查看。确认后才下载并安装。"},
                  {ui::Book,L"关于鼠卫兵",L"作者 Phoenix Feng。感谢摸鼠小工具带来的启发。关闭主窗口可退出鼠卫兵。"}}}
};
inline HWND window=nullptr;
struct Options {const wchar_t* about;void (*updates)();};
struct View {
    HWND tabs[ARRAYSIZE(topics)]{},close=nullptr,project=nullptr,updatesButton=nullptr,titles[3]{},details[3]{};
    HFONT body=nullptr,bold=nullptr;
    UINT dpi=96;
    int selected=0;
    std::wstring about;
    void (*updates)()=nullptr;
    int px(int value)const{return MulDiv(value,dpi,96);}
};
inline void refresh(HWND w,View& view){
    Card cards[3];
    const auto& topic=topics[view.selected];
    for(int i=0;i<3;i++)cards[i]=topic.cards[i];
    if(!view.about.empty()){
        if(view.selected==0)cards[2].detail=L"如果游戏以管理员身份运行，点击主面板右上角的「管理员启动」。";
        if(view.selected==1){
            cards[0].title=L"追加或补齐";
            cards[0].detail=L"勾选「补齐数量」只开缺少的客户端。点顶部「方案」保存或切换常用设置。";
        }
        if(view.selected==2){
            cards[1].detail=L"「自动排列」按设定尺寸排放。展开「高级设置」可选择屏幕或使用「智能适配」。";
            cards[2].title=L"记住布局与分屏";
            cards[2].detail=L"在「方案」中记住布局。也可在表格「更多」中按编号分配屏幕，自动排列时生效。";
        }
        if(view.selected==3){
            cards[0].detail=L"点击「窗口管理」右侧的「高级设置」，在表格中勾选目标。";
            cards[1].detail=L"默认 Ctrl + Alt + H。再按一次恢复同一批窗口。在「工具 → 快捷键」中更改或停用老板键。";
        }
        if(view.selected==5){
            cards[0].title=L"工具与托盘";
            cards[0].detail=L"「工具」可切换迷你面板、主题并设快捷键。「后台」收进托盘，右键可直接操作。";
            cards[1].title=L"软件更新";
            cards[1].detail=view.updates?L"可在下方检查更新或设置启动时自动检查。下载前会询问。":L"请从项目主页下载最新版本。";
            cards[2].detail=view.about.c_str();
        }
    }
    for(int i=0;i<3;i++){
        SetWindowTextW(view.titles[i],cards[i].title);
        SetWindowTextW(view.details[i],cards[i].detail);
    }
    if(view.project)ShowWindow(view.project,view.selected==5?SW_SHOW:SW_HIDE);
    if(view.updatesButton)ShowWindow(view.updatesButton,view.selected==5?SW_SHOW:SW_HIDE);
    InvalidateRect(w,nullptr,TRUE);
}
inline void layout(HWND w,View& view){
    RECT r{};GetClientRect(w,&r);
    auto move=[&](HWND item,int x,int y,int width,int height){
        MoveWindow(item,view.px(x),view.px(y),width,view.px(height),TRUE);
    };
    const int widths[]={66,96,96,110,66,96};
    int left=20;
    for(int i=0;i<(int)ARRAYSIZE(topics);i++){
        move(view.tabs[i],left,18,view.px(widths[i]),32);
        left+=widths[i]+6;
    }
    for(int i=0;i<3;i++){
        int y=61+i*88;
        move(view.titles[i],70,y+10,r.right-view.px(106),24);
        move(view.details[i],70,y+35,r.right-view.px(106),44);
    }
    MoveWindow(view.close,r.right-view.px(110),r.bottom-view.px(47),view.px(90),view.px(30),TRUE);
    if(view.project)MoveWindow(view.project,view.px(20),r.bottom-view.px(47),view.px(96),view.px(30),TRUE);
    if(view.updatesButton)MoveWindow(view.updatesButton,view.px(124),r.bottom-view.px(47),view.px(96),view.px(30),TRUE);
}
inline void fonts(View& view){
    if(view.body)DeleteObject(view.body);
    if(view.bold)DeleteObject(view.bold);
    view.body=CreateFontW(-view.px(14),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
    view.bold=CreateFontW(-view.px(16),0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
    for(auto item:{view.close,view.details[0],view.details[1],view.details[2]})SendMessageW(item,WM_SETFONT,(WPARAM)view.body,TRUE);
    for(auto tab:view.tabs)SendMessageW(tab,WM_SETFONT,(WPARAM)view.body,TRUE);
    if(view.project)SendMessageW(view.project,WM_SETFONT,(WPARAM)view.body,TRUE);
    if(view.updatesButton)SendMessageW(view.updatesButton,WM_SETFONT,(WPARAM)view.body,TRUE);
    for(auto item:view.titles)SendMessageW(item,WM_SETFONT,(WPARAM)view.bold,TRUE);
}
inline LRESULT CALLBACK proc(HWND w,UINT message,WPARAM wp,LPARAM lp){
    auto* view=(View*)GetWindowLongPtrW(w,GWLP_USERDATA);
    switch(message){
    case WM_CREATE:{
        view=new View;dialogTheme::frame(w);
        if(auto options=(const Options*)((CREATESTRUCTW*)lp)->lpCreateParams){
            if(options->about)view->about=options->about;
            view->updates=options->updates;
        }
        SetWindowLongPtrW(w,GWLP_USERDATA,(LONG_PTR)view);
        view->dpi=GetDpiForWindow(w);
        HINSTANCE instance=(HINSTANCE)GetWindowLongPtrW(w,GWLP_HINSTANCE);
        auto add=[&](const wchar_t* cls,const wchar_t* label,DWORD style,int id){
            return CreateWindowExW(0,cls,label,WS_CHILD|WS_VISIBLE|style,0,0,0,0,w,(HMENU)(INT_PTR)id,instance,nullptr);
        };
        for(int i=0;i<(int)ARRAYSIZE(topics);i++)view->tabs[i]=add(L"BUTTON",topics[i].tab,WS_TABSTOP|BS_OWNERDRAW,101+i);
        for(int i=0;i<3;i++){
            view->titles[i]=add(L"STATIC",L"",SS_LEFT,110+i);
            view->details[i]=add(L"STATIC",L"",SS_LEFT,120+i);
        }
        view->close=add(L"BUTTON",L"关闭",WS_TABSTOP|BS_OWNERDRAW,IDCANCEL);
        if(!view->about.empty())view->project=add(L"BUTTON",L"项目主页",WS_TABSTOP|BS_OWNERDRAW,130);
        if(view->updates)view->updatesButton=add(L"BUTTON",L"更新设置",WS_TABSTOP|BS_OWNERDRAW,131);
        fonts(*view);layout(w,*view);refresh(w,*view);
        return 0;
    }
    case WM_SIZE:if(view)layout(w,*view);return 0;
    case WM_DPICHANGED:if(view){
        view->dpi=HIWORD(wp);fonts(*view);
        auto r=(RECT*)lp;SetWindowPos(w,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
        return 0;
    }break;
    case WM_COMMAND:
        if(LOWORD(wp)==IDCANCEL){DestroyWindow(w);return 0;}
        if(view&&view->project&&LOWORD(wp)==130){ShellExecuteW(w,L"open",L"https://github.com/Phoenix1996/shuweibing",nullptr,nullptr,SW_SHOWNORMAL);return 0;}
        if(view&&view->updates&&LOWORD(wp)==131){auto updates=view->updates;DestroyWindow(w);updates();return 0;}
        if(view&&LOWORD(wp)>=101&&LOWORD(wp)<101+ARRAYSIZE(topics)){
            view->selected=LOWORD(wp)-101;
            for(auto tab:view->tabs)InvalidateRect(tab,nullptr,FALSE);
            refresh(w,*view);return 0;
        }
        break;
    case WM_DRAWITEM:if(view){
        auto& item=*(DRAWITEMSTRUCT*)lp;
        bool selected=item.CtlID==UINT(101+view->selected);
        bool close=item.CtlID==IDCANCEL;
        SetDCBrushColor(item.hDC,dialogTheme::Canvas);
        FillRect(item.hDC,&item.rcItem,(HBRUSH)GetStockObject(DC_BRUSH));
        auto fill=selected||close?dialogTheme::Accent:dialogTheme::Paper;
        ui::rounded(item.hDC,item.rcItem,fill,selected||close?fill:dialogTheme::Line,view->px(6));
        wchar_t caption[64]{};GetWindowTextW(item.hwndItem,caption,64);
        auto old=SelectObject(item.hDC,view->body);
        SetBkMode(item.hDC,TRANSPARENT);SetTextColor(item.hDC,selected||close?dialogTheme::Paper:dialogTheme::Ink);
        RECT label=item.rcItem;DrawTextW(item.hDC,caption,-1,&label,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        if((item.itemState&ODS_FOCUS)&&!(item.itemState&ODS_NOFOCUSRECT)){InflateRect(&label,-view->px(3),-view->px(3));DrawFocusRect(item.hDC,&label);}
        SelectObject(item.hDC,old);return TRUE;
    }break;
    case WM_CTLCOLORSTATIC:{
        auto dc=(HDC)wp;SetTextColor(dc,dialogTheme::Ink);SetBkMode(dc,TRANSPARENT);
        return dialogTheme::brush(dc,dialogTheme::Paper);
    }
    case WM_PAINT:if(view){
        PAINTSTRUCT paint{};HDC dc=BeginPaint(w,&paint);RECT r{};GetClientRect(w,&r);
        SetDCBrushColor(dc,dialogTheme::Canvas);FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
        for(int i=0;i<3;i++){
            int y=61+i*88;
            ui::rounded(dc,{view->px(20),view->px(y),r.right-view->px(20),view->px(y+80)},dialogTheme::Paper,dialogTheme::Line,view->px(8));
            ui::rounded(dc,{view->px(32),view->px(y+11),view->px(60),view->px(y+39)},dialogTheme::Tint,dialogTheme::Tint,view->px(6));
            ui::symbol(dc,{view->px(37),view->px(y+16),view->px(55),view->px(y+34)},topics[view->selected].cards[i].icon,dialogTheme::Accent);
        }
        EndPaint(w,&paint);return 0;
    }break;
    case WM_DESTROY:
        if(window==w)window=nullptr;
        break;
    case WM_NCDESTROY:
        if(view){DeleteObject(view->body);DeleteObject(view->bold);delete view;}
        break;
    }
    return DefWindowProcW(w,message,wp,lp);
}
inline void open(HWND owner,HINSTANCE instance,Options options={}){
    if(window&&GetWindow(window,GW_OWNER)!=owner)DestroyWindow(window);
    if(window){
        SetWindowPos(window,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW);
        SetForegroundWindow(window);SetFocus(GetDlgItem(window,101));return;
    }
    WNDCLASSW cls{};cls.hInstance=instance;cls.lpfnWndProc=proc;cls.lpszClassName=L"SWB.Help";
    cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));
    RegisterClassW(&cls);
    auto dpi=GetDpiForWindow(owner);
    constexpr DWORD style=WS_POPUP|WS_CAPTION|WS_SYSMENU;
    RECT bounds{0,0,MulDiv(620,dpi,96),MulDiv(380,dpi,96)};
    AdjustWindowRectExForDpi(&bounds,style,FALSE,WS_EX_DLGMODALFRAME,dpi);
    int width=bounds.right-bounds.left,height=bounds.bottom-bounds.top;
    RECT parent{};GetWindowRect(owner,&parent);
    MONITORINFO monitor{sizeof(monitor)};GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&monitor);
    auto centered=[](LONG a,LONG b,int size,LONG min,LONG max){return std::clamp((a+b-size)/2,min,std::max(min,max-size));};
    window=CreateWindowExW(WS_EX_DLGMODALFRAME,cls.lpszClassName,L"鼠卫兵 · 使用说明",style,
        centered(parent.left,parent.right,width,monitor.rcWork.left,monitor.rcWork.right),
        centered(parent.top,parent.bottom,height,monitor.rcWork.top,monitor.rcWork.bottom),
        width,height,owner,nullptr,instance,&options);
    if(window){
        SetWindowPos(window,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW);
        SetForegroundWindow(window);SetFocus(GetDlgItem(window,101));
    }
}
}

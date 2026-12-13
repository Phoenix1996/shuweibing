#pragma once
#include "ui.h"
#include <commctrl.h>
#include <dwmapi.h>

static int hotkeyModifiers(WORD);
static std::wstring hotkeyName(int,int);

// All application dialogs run on the manager UI thread.
namespace dialogTheme {
inline bool dark=false;
inline COLORREF Canvas=ui::Canvas,Paper=ui::Paper,Ink=ui::Ink,Line=ui::Line,Tint=ui::Tint,Accent=ui::Accent;
inline void select(int theme,bool systemDark){
    dark=theme==2||(theme==0&&systemDark);
    bool blue=theme==3;
    Canvas=dark?RGB(15,30,30):blue?RGB(241,246,253):RGB(242,247,245);
    Paper=dark?RGB(27,42,42):RGB(255,255,255);
    Ink=dark?RGB(228,243,239):RGB(24,51,50);
    Line=dark?RGB(56,80,77):RGB(219,230,227);
    Tint=dark?RGB(34,63,59):blue?RGB(226,239,253):RGB(231,243,239);
    Accent=dark?RGB(128,217,195):blue?RGB(50,103,165):RGB(23,105,98);
}
inline void frame(HWND w){
    BOOL enabled=dark;
    DwmSetWindowAttribute(w,20,&enabled,sizeof(enabled));
    DwmSetWindowAttribute(w,35,&Canvas,sizeof(Canvas));
    DwmSetWindowAttribute(w,36,&Ink,sizeof(Ink));
}
inline LRESULT brush(HDC dc,COLORREF color){
    SetDCBrushColor(dc,color);SetBkColor(dc,color);SetTextColor(dc,Ink);
    return (LRESULT)GetStockObject(DC_BRUSH);
}
inline LRESULT CALLBACK skin(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR){
    switch(msg){
    case WM_NCDESTROY:RemoveWindowSubclass(w,skin,id);break;
    case WM_CTLCOLORDLG:case WM_CTLCOLORBTN:case WM_CTLCOLORSTATIC:
        return brush((HDC)wp,Canvas);
    case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:return brush((HDC)wp,Paper);
    case WM_NOTIFY:{
        auto hdr=(NMHDR*)lp;
        if(hdr->code!=NM_CUSTOMDRAW)break;
        wchar_t type[32]{};GetClassNameW(hdr->hwndFrom,type,32);
        if(lstrcmpiW(type,L"Button"))break;
        auto& draw=*(NMCUSTOMDRAW*)lp;
        if(draw.dwDrawStage!=CDDS_PREPAINT)break;
        auto dc=draw.hdc;auto button=hdr->hwndFrom;
        auto kind=GetWindowLongW(button,GWL_STYLE)&BS_TYPEMASK;
        bool check=kind==BS_AUTOCHECKBOX;
        bool active=check?SendMessageW(button,BM_GETCHECK,0,0)==BST_CHECKED:
            kind==BS_DEFPUSHBUTTON||LOWORD(SendMessageW(w,DM_GETDEFID,0,0))==hdr->idFrom;
        bool hover=draw.uItemState&(CDIS_HOT|CDIS_SELECTED);
        auto fill=active?Accent:hover?Tint:Paper;
        int save=SaveDC(dc);
        FillRect(dc,&draw.rc,(HBRUSH)brush(dc,Canvas));
        RECT label=draw.rc;
        if(check){
            int d=MulDiv(16,GetDpiForWindow(w),96),y=(label.bottom-d)/2;
            RECT box{0,y,d,y+d};
            ui::rounded(dc,box,fill,active?Accent:Line,4);
            if(active){
                SetBkMode(dc,TRANSPARENT);SetTextColor(dc,Paper);
                DrawTextW(dc,L"✓",1,&box,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
            }
            label.left+=d+8;
        }else ui::rounded(dc,label,fill,active||hover?Accent:Line,6);
        wchar_t caption[256]{};GetWindowTextW(button,caption,256);
        SelectObject(dc,(HFONT)SendMessageW(button,WM_GETFONT,0,0));
        SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,!IsWindowEnabled(button)?GetSysColor(COLOR_GRAYTEXT):active&&!check?Paper:Ink);
        DrawTextW(dc,caption,-1,&label,DT_SINGLELINE|DT_VCENTER|(check?DT_LEFT:DT_CENTER));
        if((draw.uItemState&CDIS_FOCUS)&&!(SendMessageW(w,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS)){
            InflateRect(&label,-3,-3);DrawFocusRect(dc,&label);
        }
        RestoreDC(dc,save);return CDRF_SKIPDEFAULT;
    }}
    return DefSubclassProc(w,msg,wp,lp);
}
// The common hotkey control ignores WM_CTLCOLOREDIT. Keep its keyboard handling.
inline LRESULT CALLBACK chord(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR){
    if(msg==WM_NCDESTROY)RemoveWindowSubclass(w,chord,id);
    if(msg==WM_ERASEBKGND)return TRUE;
    if(msg==WM_PAINT||msg==WM_PRINTCLIENT){
        PAINTSTRUCT ps{};
        HDC dc=msg==WM_PAINT?BeginPaint(w,&ps):(HDC)wp;
        int saved=SaveDC(dc);RECT r{};GetClientRect(w,&r);
        FillRect(dc,&r,(HBRUSH)brush(dc,Paper));
        if(GetFocus()==w)FrameRect(dc,&r,(HBRUSH)brush(dc,Accent));
        WORD code=(WORD)SendMessageW(w,HKM_GETHOTKEY,0,0);
        auto label=code?hotkeyName(LOBYTE(code),hotkeyModifiers(code)):L"按下快捷键";
        SelectObject(dc,(HFONT)SendMessageW(w,WM_GETFONT,0,0));
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,Ink);
        r.left+=MulDiv(6,GetDpiForWindow(w),96);
        DrawTextW(dc,label.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
        RestoreDC(dc,saved);
        if(msg==WM_PAINT)EndPaint(w,&ps);
        return 0;
    }
    auto result=DefSubclassProc(w,msg,wp,lp);
    if(msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==HKM_SETHOTKEY||(msg>=WM_KEYFIRST&&msg<=WM_KEYLAST))
        InvalidateRect(w,nullptr,FALSE);
    return result;
}
inline void style(HWND w){
    frame(w);SetWindowSubclass(w,skin,1,0);
    for(HWND child=GetWindow(w,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
        wchar_t type[32]{};GetClassNameW(child,type,32);
        if(!lstrcmpiW(type,L"msctls_hotkey32"))SetWindowSubclass(child,chord,1,0);
        if(!lstrcmpiW(type,L"Edit")||!lstrcmpiW(type,L"msctls_hotkey32")||!lstrcmpiW(type,L"ListBox"))
            SetWindowTheme(child,dark?L"DarkMode_Explorer":L"Explorer",nullptr);
    }
}
}

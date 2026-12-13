static bool systemDark(){
    DWORD light=1,n=sizeof(light);
    return RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&n)==ERROR_SUCCESS&&!light;
}

// The same modal result IDs are used by the existing launch, update and close handlers.
struct Prompt {
    const TASKDIALOGCONFIG& spec;
    int radio=0;
    BOOL checked=FALSE;
};
static INT_PTR CALLBACK promptProc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    constexpr int List=300,Verify=301;
    if(msg==WM_INITDIALOG){
        SetWindowLongPtrW(w,DWLP_USER,lp);
        auto& state=*(Prompt*)lp;
        auto& spec=state.spec;
        SetWindowTextW(w,spec.pszWindowTitle);
        HFONT font=(HFONT)SendMessageW(w,WM_GETFONT,0,0);
        auto px=[&](int n){return MulDiv(n,GetDpiForWindow(w),96);};
        int margin=px(20),gap=px(8),width=px(spec.cRadioButtons?540:440),y=margin;
        auto add=[&](LPCWSTR cls,LPCWSTR label,DWORD style,int id,int x,int top,int cx,int cy){
            HWND child=CreateWindowExW(0,cls,label,WS_CHILD|WS_VISIBLE|style,x,top,cx,cy,w,(HMENU)(INT_PTR)id,instance,nullptr);
            SendMessageW(child,WM_SETFONT,(WPARAM)font,FALSE);
            return child;
        };
        HDC dc=GetDC(w);auto old=SelectObject(dc,font);
        auto measure=[&](LPCWSTR label){
            SIZE size{};GetTextExtentPoint32W(dc,label,lstrlenW(label),&size);return int(size.cx);
        };
        S body=spec.pszMainInstruction?spec.pszMainInstruction:L"";
        if(spec.pszContent){
            if(!body.empty())body+=L"\n\n";
            body+=spec.pszContent;
        }
        RECT textRect{0,0,width,0};
        DrawTextW(dc,body.c_str(),-1,&textRect,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
        int height=textRect.bottom+px(6);
        if(height>px(208)||textRect.right>width){
            S lines;
            for(wchar_t ch:body){if(ch==L'\n'&&(lines.empty()||lines.back()!=L'\r'))lines+=L'\r';lines+=ch;}
            height=px(208);
            add(L"EDIT",lines.c_str(),WS_TABSTOP|WS_VSCROLL|ES_MULTILINE|ES_READONLY,302,margin,y,width,height);
        }else add(L"STATIC",body.c_str(),SS_NOPREFIX,303,margin,y,width,height);
        y+=height+gap;
        if(spec.cRadioButtons){
            int listHeight=px(154),extent=width;
            HWND list=add(L"LISTBOX",L"",WS_TABSTOP|WS_VSCROLL|WS_HSCROLL|LBS_NOINTEGRALHEIGHT,List,margin,y,width,listHeight);
            for(UINT i=0;i<spec.cRadioButtons;i++){
                auto& option=spec.pRadioButtons[i];
                auto index=SendMessageW(list,LB_ADDSTRING,0,(LPARAM)option.pszButtonText);
                if(index>=0){
                    SendMessageW(list,LB_SETITEMDATA,index,option.nButtonID);
                    if(option.nButtonID==spec.nDefaultRadioButton)SendMessageW(list,LB_SETCURSEL,index,0);
                    extent=std::max(extent,measure(option.pszButtonText)+gap);
                }
            }
            SendMessageW(list,LB_SETHORIZONTALEXTENT,extent,0);y+=listHeight+gap;
        }
        if(spec.pszVerificationText){
            add(L"BUTTON",spec.pszVerificationText,WS_TABSTOP|BS_AUTOCHECKBOX,Verify,margin,y,width,px(28));
            CheckDlgButton(w,Verify,state.checked?BST_CHECKED:BST_UNCHECKED);y+=px(28)+gap;
        }
        std::vector<TASKDIALOG_BUTTON> buttons;
        for(UINT i=0;i<spec.cButtons;i++)buttons.push_back(spec.pButtons[i]);
        if(spec.dwCommonButtons&TDCBF_OK_BUTTON)buttons.push_back({IDOK,L"确定"});
        if(spec.dwCommonButtons&TDCBF_CANCEL_BUTTON)buttons.push_back({IDCANCEL,L"取消"});
        int total=-gap;
        auto buttonWidth=[&](LPCWSTR label){return std::max(px(84),measure(label)+px(30));};
        for(auto b:buttons)total+=buttonWidth(b.pszButtonText)+gap;
        bool stack=total>width;
        if(buttons.empty()){EndDialog(w,IDCANCEL);return TRUE;}
        int x=margin+width-total,def=spec.nDefaultButton?spec.nDefaultButton:buttons.front().nButtonID;
        for(auto b:buttons){
            int cx=stack?width:buttonWidth(b.pszButtonText);
            add(L"BUTTON",b.pszButtonText,WS_TABSTOP|(b.nButtonID==def?BS_DEFPUSHBUTTON:BS_PUSHBUTTON),
                b.nButtonID,stack?margin:x,y,cx,px(34));
            if(stack)y+=px(34)+gap;else x+=cx+gap;
        }
        SelectObject(dc,old);ReleaseDC(w,dc);
        RECT r{0,0,width+2*margin,y+(stack?-gap:px(34))+margin};
        AdjustWindowRectExForDpi(&r,GetWindowLongW(w,GWL_STYLE),FALSE,GetWindowLongW(w,GWL_EXSTYLE),GetDpiForWindow(w));
        RECT parent{};GetWindowRect(spec.hwndParent,&parent);
        MONITORINFO mi{sizeof(mi)};GetMonitorInfoW(MonitorFromWindow(spec.hwndParent,MONITOR_DEFAULTTONEAREST),&mi);
        auto area=mi.rcWork;
        LONG cx=r.right-r.left,cy=r.bottom-r.top;
        LONG left=std::clamp((parent.left+parent.right-cx)/2,area.left,std::max(area.left,area.right-cx));
        LONG top=std::clamp((parent.top+parent.bottom-cy)/2,area.top,std::max(area.top,area.bottom-cy));
        SetWindowPos(w,nullptr,left,top,cx,cy,SWP_NOZORDER|SWP_NOACTIVATE);
        dialogTheme::style(w);
        SendMessageW(w,DM_SETDEFID,def,0);
        SetFocus(GetDlgItem(w,spec.cRadioButtons?List:def));
        return FALSE;
    }
    if(msg==WM_CLOSE||msg==WM_COMMAND){
        auto state=(Prompt*)GetWindowLongPtrW(w,DWLP_USER);
        if(!state)return FALSE;
        int id=msg==WM_CLOSE?IDCANCEL:LOWORD(wp);
        if(id!=IDCANCEL&&(HIWORD(wp)!=BN_CLICKED||id>=List||!GetDlgItem(w,id)))return FALSE;
        if(state->spec.cRadioButtons&&id==IDOK){
            int index=(int)SendDlgItemMessageW(w,List,LB_GETCURSEL,0,0);
            if(index==LB_ERR)return TRUE;
            state->radio=(int)SendDlgItemMessageW(w,List,LB_GETITEMDATA,index,0);
        }
        if(state->spec.pszVerificationText)state->checked=IsDlgButtonChecked(w,Verify)==BST_CHECKED;
        EndDialog(w,id);return TRUE;
    }
    return FALSE;
}
static HRESULT showPrompt(const TASKDIALOGCONFIG* spec,int* choice,int* radio,BOOL* checked){
    dialogTheme::select(cfg.theme,systemDark());
    Prompt state{*spec,0,(spec->dwFlags&TDF_VERIFICATION_FLAG_CHECKED)!=0};
    INT_PTR result=DialogBoxParamW(instance,MAKEINTRESOURCEW(109),spec->hwndParent,promptProc,(LPARAM)&state);
    if(result==-1)return TaskDialogIndirect(spec,choice,radio,checked);
    *choice=(int)result;
    if(radio)*radio=state.radio;
    if(checked)*checked=state.checked;
    return S_OK;
}
static int promptBox(HWND owner,LPCWSTR body,LPCWSTR title,UINT flags){
    TASKDIALOG_BUTTON choices[]={{IDYES,L"确认"},{IDNO,L"取消"}};
    TASKDIALOGCONFIG spec{sizeof(spec)};
    spec.hwndParent=owner;spec.pszWindowTitle=title;spec.pszContent=body;
    spec.dwFlags=TDF_ALLOW_DIALOG_CANCELLATION|TDF_POSITION_RELATIVE_TO_WINDOW;
    if((flags&MB_TYPEMASK)==MB_YESNO){
        spec.pButtons=choices;spec.cButtons=2;spec.nDefaultButton=IDNO;
    }else spec.dwCommonButtons=TDCBF_OK_BUTTON;
    int result=IDCANCEL;showPrompt(&spec,&result,nullptr,nullptr);return result;
}

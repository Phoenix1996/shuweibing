#pragma once
#include <windows.h>
#include <gdiplus.h>
#include <algorithm>

// Windows GDI+ supplies antialiased vector decoration; controls remain native.
namespace ui {
struct Session {ULONG_PTR token=0;Session(){Gdiplus::GdiplusStartupInput input;Gdiplus::GdiplusStartup(&token,&input,nullptr);}~Session(){if(token)Gdiplus::GdiplusShutdown(token);}};
enum Symbol {Play,Folder,Window,Refresh,Arrange,Sound,Hide,Show,Book,Monitor,Shield,Chevron,Info,Search};
constexpr COLORREF Accent=RGB(35,112,106), Ink=RGB(29,48,58), Paper=RGB(255,255,255),
    Canvas=RGB(243,246,249), Line=RGB(218,227,233), Tint=RGB(230,243,241);
inline Gdiplus::Color color(COLORREF value){return Gdiplus::Color(255,GetRValue(value),GetGValue(value),GetBValue(value));}
inline void rounded(HDC dc,RECT r,COLORREF fill,COLORREF border,int radius){
    using namespace Gdiplus;Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);float x=(float)r.left+.5f,y=(float)r.top+.5f,w=(float)(r.right-r.left)-1,h=(float)(r.bottom-r.top)-1,d=(float)std::min(radius*2,(int)h);if(w<d||h<d)return;GraphicsPath p;p.AddArc(x,y,d,d,180,90);p.AddArc(x+w-d,y,d,d,270,90);p.AddArc(x+w-d,y+h-d,d,d,0,90);p.AddArc(x,y+h-d,d,d,90,90);p.CloseFigure();SolidBrush b(color(fill));Pen pen(color(border));g.FillPath(&b,&p);g.DrawPath(&pen,&p);
}
inline void symbol(HDC dc,RECT r,Symbol kind,COLORREF ink){
    using namespace Gdiplus;Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);g.TranslateTransform((REAL)r.left,(REAL)r.top);g.ScaleTransform((r.right-r.left)/20.f,(r.bottom-r.top)/20.f);Pen p(color(ink),1.55f);p.SetStartCap(LineCapRound);p.SetEndCap(LineCapRound);p.SetLineJoin(LineJoinRound);SolidBrush b(color(ink));
    auto line=[&](float a,float c,float d,float e){g.DrawLine(&p,a,c,d,e);};
    if(kind==Play){PointF points[]={{7,4},{16,10},{7,16}};g.FillPolygon(&b,points,3);}
    else if(kind==Folder){line(2,6,2,16);line(2,16,18,16);line(18,16,18,6);line(18,6,10,6);line(10,6,8,3);line(8,3,2,3);line(2,3,2,6);line(2,8,18,8);}
    else if(kind==Window||kind==Monitor){g.DrawRectangle(&p,2.f,3.f,16.f,12.f);if(kind==Window)line(2,7,18,7);else{line(10,15,10,18);line(6,18,14,18);}}
    else if(kind==Refresh){g.DrawArc(&p,3.f,3.f,14.f,14.f,35.f,275.f);line(15,2,16,6);line(16,6,12,6);}
    else if(kind==Arrange){g.DrawRectangle(&p,2.f,2.f,6.f,6.f);g.DrawRectangle(&p,12.f,2.f,6.f,6.f);g.DrawRectangle(&p,2.f,12.f,6.f,6.f);g.DrawRectangle(&p,12.f,12.f,6.f,6.f);}
    else if(kind==Sound){PointF points[]={{2,7},{6,7},{11,3},{11,17},{6,13},{2,13}};g.DrawPolygon(&p,points,6);g.DrawArc(&p,10.f,4.f,7.f,12.f,-65.f,130.f);}
    else if(kind==Show||kind==Hide){GraphicsPath path;path.AddBezier(1.f,10.f,6.f,2.f,14.f,2.f,19.f,10.f);path.AddBezier(19.f,10.f,14.f,18.f,6.f,18.f,1.f,10.f);g.DrawPath(&p,&path);g.DrawEllipse(&p,7.f,7.f,6.f,6.f);if(kind==Hide)line(3,18,17,2);}
    else if(kind==Book){line(10,5,10,18);line(10,5,4,3);line(4,3,2,4);line(2,4,2,16);line(2,16,10,18);line(10,5,16,3);line(16,3,18,4);line(18,4,18,16);line(18,16,10,18);}
    else if(kind==Shield){PointF points[]={{10,2},{18,5},{17,12},{14,16},{10,19},{6,16},{3,12},{2,5}};g.DrawPolygon(&p,points,8);line(6,10,9,13);line(9,13,14,7);}
    else if(kind==Chevron){line(7,4,13,10);line(13,10,7,16);}
    else if(kind==Info){g.DrawEllipse(&p,2.f,2.f,16.f,16.f);line(10,9,10,14);g.FillEllipse(&b,9.f,5.f,2.f,2.f);}
    else if(kind==Search){g.DrawEllipse(&p,2.f,2.f,11.f,11.f);line(12,12,18,18);}
}
}

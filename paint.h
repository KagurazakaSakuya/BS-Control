#pragma once
#include <gdiplus.h>
#pragma comment(lib,"gdiplus.lib")
namespace ui {
using namespace Gdiplus;
using Ink=DWORD;
constexpr int width=524,height=534;
constexpr Ink bg=0x10151D, panel=0x1A212D, surface=0x232D3A, edge=0x303A49, muted=0xA4B3C6,
    subtle=0x8395AD, paper=0xF2F6FD, green=0x62E5C3, dark=0x0A2824, blue=0x95BEFF, amber=0xF6BE76;
inline Color color(Ink value, BYTE alpha=255) { return Color(alpha,BYTE(value>>16),BYTE(value>>8),BYTE(value)); }
enum class Symbol { Sun, Moon, Bluetooth, More, Link, Left, Right, Check, Add, Close, Radar };
struct Brushwork {
    Graphics g;
    Brushwork(HDC dc,float scale): g(dc) {
        g.SetPageUnit(UnitPixel);
        g.ScaleTransform(scale,scale);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.Clear(color(bg));
    }
    void rounded(GraphicsPath& p,float x,float y,float w,float h,float r) {
        float d=2*r;
        p.AddArc(x,y,d,d,180,90); p.AddArc(x+w-d,y,d,d,270,90);
        p.AddArc(x+w-d,y+h-d,d,d,0,90); p.AddArc(x,y+h-d,d,d,90,90);
        p.CloseFigure();
    }
    void box(float x,float y,float w,float h,float r,Ink ink,Ink border=0) {
        GraphicsPath p;
        rounded(p,x,y,w,h,r);
        SolidBrush b(color(ink)); g.FillPath(&b,&p);
        if(border){Pen pen(color(border));g.DrawPath(&pen,&p);}
    }
    void disc(float x,float y,float r,Ink ink,BYTE alpha=255) {
        SolidBrush b(color(ink,alpha));
        g.FillEllipse(&b,x-r,y-r,r*2,r*2);
    }
    void line(float x1,float y1,float x2,float y2,Ink ink,float weight=1.6f) {
        Pen p(color(ink),weight);p.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
        g.DrawLine(&p,x1,y1,x2,y2);
    }
    void text(float x,float y,float w,float h,const wstring& val,float size,Ink ink,bool bold=false,
              StringAlignment align=StringAlignmentNear,bool latin=false) {
        Font font(latin?L"Segoe UI":L"Microsoft YaHei UI",size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
        SolidBrush b(color(ink));
        StringFormat format(StringFormat::GenericTypographic());
        format.SetFormatFlags(StringFormatFlagsNoWrap);
        format.SetAlignment(align);
        format.SetLineAlignment(StringAlignmentCenter);
        format.SetTrimming(StringTrimmingEllipsisCharacter);
        g.DrawString(val.c_str(),-1,&font,RectF(x,y,w,h),&format,&b);
    }
    void mid(float x,float y,float w,float h,const wstring& s,float size,Ink ink,bool bold=false) {
        text(x,y,w,h,s,size,ink,bold,StringAlignmentCenter);
    }
    void icon(Symbol sym,float x,float y,Ink ink) {
        Pen pen(color(ink),1.65f); pen.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
        auto l=[&](float a,float b,float c,float d){line(x+a,y+b,x+c,y+d,ink,1.65f);};
        switch(sym) {
        case Symbol::Sun:
            g.DrawEllipse(&pen,x-4.5f,y-4.5f,9.f,9.f);
            l(0,-7,0,-9); l(0,7,0,9);l(-7,0,-9,0);l(7,0,9,0);
            for(int a:{-1,1}) for(int b:{-1,1})l(a*5.2f,b*5.2f,a*6.5f,b*6.5f);
            break;
        case Symbol::Moon:{
            GraphicsPath path;
            path.AddBezier(x-1,y-8,x-5,y-1,x+2,y+5,x+8,y+2);
            path.AddBezier(x+8,y+2,x+5,y+12,x-8,y+9,x-8,y);
            path.AddBezier(x-8,y,x-8,y-4,x-5,y-7,x-1,y-8);
            g.DrawPath(&pen,&path); break;
        }
        case Symbol::Bluetooth:
            l(-5,-5,5,4); l(5,4,0,8); l(0,8,0,-8); l(0,-8,5,-4);l(5,-4,-5,5);
            break;
        case Symbol::More: for(int i:{-5,0,5}) disc(x+i,y,1.5f,ink);break;
        case Symbol::Link:{
            GraphicsPath path;
            path.AddLine(x-8,y-6,x+8,y-6);path.AddBezier(x+8,y-6,x+12,y-6,x+12,y-4,x+12,y+2);
            path.AddBezier(x+12,y+2,x+12,y+7,x+7,y+7,x+4,y+5);
            path.AddBezier(x+4,y+5,x+1,y+1,x-1,y+1,x-4,y+5);
            path.AddBezier(x-4,y+5,x-7,y+7,x-12,y+7,x-12,y+2);
            path.AddBezier(x-12,y+2,x-12,y-4,x-12,y-6,x-8,y-6);
            g.DrawPath(&pen,&path);
            l(-5,-1,-3,-1); l(5,-1,3,-1); break;
        }
        case Symbol::Add: l(-6,0,6,0);l(0,-6,0,6);break;
        case Symbol::Check: l(-4,0,-1,3); l(-1,3,5,-3); break;
        case Symbol::Left: l(2,-5,-3,0); l(-3,0,2,5);break;
        case Symbol::Right: l(-2,-5,3,0); l(3,0,-2,5);break;
        case Symbol::Close: l(-4,-4,4,4); l(-4,4,4,-4);break;
        case Symbol::Radar:
            for(int i:{-1,1}) for(float r:{7.f,11.f}) g.DrawArc(&pen,x-r,y-r,r*2,r*2,i<0?136.f:-44.f,88.f);
            disc(x,y,2.6f,ink);break;
        }
    }
    void signal(float x,float y,int db) {
        int n = db==0?0:db>=-63?4:db>=-72?3:db>=-82?2:1;
        for(int i=0;i<4;i++) {
            float h=3+2.5f*i;
            box(x+4*i,y-h,2.4f,h,1.f,i<n?muted:0x415065);
        }
    }
    // Angled enclosure, glass face and two small optical windows.
    void device(float x,float y,Ink led,float scale=1.f) {
        auto old=g.Save();
        g.TranslateTransform(x,y);
        g.ScaleTransform(scale,scale);
        SolidBrush shadow(color(0x050911,130));
        g.FillEllipse(&shadow,-21.f,14.f,43.f,8.f);
        GraphicsPath body;
        body.AddBezier(-19.f,-15.f,-19.f,-19.f,-10.f,-21.f,-6.f,-21.f);
        body.AddLine(-6.f,-21.f,16.f,-18.f);
        body.AddBezier(16.f,-18.f,20.f,-17.f,21.f,-14.f,21.f,-11.f);
        body.AddLine(21.f,-11.f,21.f,11.f);
        body.AddBezier(21.f,11.f,21.f,15.f,15.f,18.f,10.f,19.f);
        body.AddLine(10.f,19.f,-15.f,16.f);body.CloseFigure();
        LinearGradientBrush caseFill(PointF(11,-21),PointF(17,18), color(0x8291A6),color(0x2C3848));
        g.FillPath(&caseFill,&body);
        Pen rim(color(0xA6B8CF,160),0.85f);g.DrawPath(&rim,&body);
        Matrix skew(1.f,.094f,0.f,1.f,-3.f,1.f);
        g.MultiplyTransform(&skew);
        box(-16.5f,-17.f,33,34,6,0x212B3B,0x8F9FB5);
        GraphicsPath front;rounded(front,-15,-15.5f,30,31,5);
        LinearGradientBrush glass(PointF(-10,-14),PointF(6,13),color(0x3D4C62),color(0x090E17));
        g.FillPath(&glass,&front);
        for(float u : {-7.f,7.f}) {
            disc(u,1,5,0x435066);disc(u,1,4.2f,0x080E1A);
            disc(u,1,2.6f,0x172236);disc(u-.7f,.1f,1.1f,0x586D88);
        }
        disc(0,-10,4.3f,led,30);disc(0,-10,2.6f,led,50);disc(0,-10,1.45f,led);
        for(int i=-1;i<=1;i++)disc(i*4.f,10,0.8f,0x46566D);
        g.Restore(old);
    }
};
}

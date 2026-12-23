// The logo and every button icon draw, and stay inside their square, at the sizes Perch uses.
#include "../src/presentation/theme.h"
#include "../src/presentation/logo.h"
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace dayapp;
namespace {
int checks=0;
void expect(bool ok,const std::string& message){++checks;if(!ok)throw std::runtime_error(message);}
const int side=64,margin=8;
struct Canvas {
    HDC dc=CreateCompatibleDC(nullptr);HBITMAP bitmap=nullptr;HGDIOBJ old=nullptr;DWORD* pixels=nullptr;
    Canvas() {
        BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),side,-side,1,32,BI_RGB};
        bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,reinterpret_cast<void**>(&pixels),nullptr,0);old=SelectObject(dc,bitmap);
    }
    ~Canvas(){SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);}
    int draw(ui::Icon kind,int size,bool solid,bool& outside) {
        std::fill(pixels,pixels+side*side,0);
        ui::icon(dc,kind,static_cast<float>(margin),static_cast<float>(margin),static_cast<float>(size),RGB(255,255,255),solid);
        return inked(size,outside);
    }
    int logo(int size,bool& outside,double time,bool plain) {
        std::fill(pixels,pixels+side*side,0);
        ui::brandMark(dc,static_cast<float>(margin),static_cast<float>(margin),static_cast<float>(size),plain?RGB(1,1,1):RGB(255,255,255),plain?RGB(255,255,255):RGB(0,0,0),time);
        return inked(size,outside);
    }
    int inked(int size,bool& outside) {
        GdiFlush();
        int count=0;outside=false;
        for(int y=0;y<side;++y)for(int x=0;x<side;++x)if(pixels[y*side+x]&0xFFFFFF) {
            ++count;if(x<margin||y<margin||x>=margin+size||y>=margin+size)outside=true;
        }
        return count;
    }
};
void run() {
    Canvas canvas;bool outside=false;
    for(int kind=0;kind<=static_cast<int>(ui::Icon::HideTaskbar);++kind)for(int size:{12,14,18,22,44}) {
        auto name="icon "+std::to_string(kind)+" at "+std::to_string(size);
        expect(canvas.draw(static_cast<ui::Icon>(kind),size,false,outside)>=size,name+" is drawn");
        expect(!outside,name+" stays inside its square");
    }
    for(int size:{22,24,30,44}) {
        for(double time=0;time<=ui::LogoFlight;time+=50)for(bool plain:{false,true}) {
            auto name="the logo at "+std::to_string(size)+", "+std::to_string(static_cast<int>(time))+" ms";
            expect(canvas.logo(size,outside,time,plain)>=size*size/4,name+" is drawn");
            expect(!outside,name+" stays inside its square");
        }
        canvas.logo(size,outside,0,false);std::vector<DWORD> still(canvas.pixels,canvas.pixels+side*side);
        canvas.logo(size,outside,ui::LogoFlight,false);
        expect(std::equal(still.begin(),still.end(),canvas.pixels),"a flight ends where it began at "+std::to_string(size));
        canvas.logo(size,outside,225,false);
        expect(!std::equal(still.begin(),still.end(),canvas.pixels),"the wings move at "+std::to_string(size));
    }
    for(int size:{16,20,24,32})for(double time:{0.,225.,1100.}) {
        HICON icon=ui::brandIcon(size,time);ICONINFO info{};BITMAP picture{};
        expect(icon&&GetIconInfo(icon,&info)&&GetObjectW(info.hbmColor,sizeof(picture),&picture)&&picture.bmWidth==size,"the tray icon is made at "+std::to_string(size));
        DeleteObject(info.hbmColor);DeleteObject(info.hbmMask);DestroyIcon(icon);
    }
    int hollow=canvas.draw(ui::Icon::Star,18,false,outside),filled=canvas.draw(ui::Icon::Star,18,true,outside);
    expect(filled>hollow&&!outside,"a chosen star is filled in");
}
}
int main() {
    ULONG_PTR token=0;Gdiplus::GdiplusStartupInput startup;
    if(Gdiplus::GdiplusStartup(&token,&startup,nullptr)!=Gdiplus::Ok)return 1;
    int result=0;
    try{run();std::cout<<"PASS: "<<checks<<" icon checks.\n";}
    catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<"\n";result=1;}
    Gdiplus::GdiplusShutdown(token);return result;
}

// The logo and every button icon draw, and stay inside their square, at the sizes Perch uses.
#include "../src/presentation/theme.h"
#include <iostream>
#include <stdexcept>
#include <string>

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
    int logo(int size,bool& outside) {
        std::fill(pixels,pixels+side*side,0);
        ui::brandMark(dc,static_cast<float>(margin),static_cast<float>(margin),static_cast<float>(size),RGB(255,255,255),RGB(0,0,0));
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
        expect(canvas.logo(size,outside)>=size*size/4,"the logo is drawn at "+std::to_string(size));
        expect(!outside,"the logo stays inside its square at "+std::to_string(size));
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

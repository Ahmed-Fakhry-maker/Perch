// The file shelf, the media controls and the rules that keep the notch on top. No files are touched.
#include "../src/domain/file_shelf.h"
#include "../src/application/notch_presenter.h"
#include "../src/application/media_clock.h"
#include <iostream>
#include <stdexcept>

using namespace dayapp;
namespace {
int checks=0;
void expect(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
void shelf() {
    expect(FileShelf::usable(L"C:\\Notes\\plan.txt")&&FileShelf::usable(L"\\\\server\\share\\deck.pptx")&&FileShelf::usable(L"d:/photos"),"full paths");
    expect(!FileShelf::usable(L"plan.txt")&&!FileShelf::usable(L"")&&!FileShelf::usable(L"C:plan.txt")&&!FileShelf::usable(L"C:\\a\nb"),"anything else is refused");
    FileShelf shelf;
    expect(shelf.add({L"C:\\a.txt",L"C:\\b.txt",L"relative.txt"})==2&&shelf.size()==2,"only full paths are kept");
    expect(shelf.items()[0]==L"C:\\a.txt"&&shelf.items()[1]==L"C:\\b.txt","dropped files keep their order");
    expect(shelf.add({L"C:\\c.txt"})==1&&shelf.items()[0]==L"C:\\c.txt","the newest file comes first");
    expect(shelf.add({L"c:/B.TXT"})==0&&shelf.size()==3&&shelf.items()[0]==L"c:/B.TXT","a file already there moves to the front, whatever its case or slashes");
    expect(shelf.remove(L"C:\\b.txt")&&shelf.size()==2&&!shelf.remove(L"C:\\b.txt"),"remove");
    FileShelf full;
    for(int i=0;i<60;++i)full.add({L"C:\\files\\"+std::to_wstring(i)+L".txt"});
    expect(full.size()==FileShelf::capacity&&full.items()[0]==L"C:\\files\\59.txt","the oldest files leave a full shelf");
    auto again=FileShelf::load(L"\xFEFF"+shelf.save()+L"not a path\r\nC:\\a.txt\r\n\r\n");
    expect(again.items()==shelf.items(),"saved and read back, ignoring junk, repeats and Windows line ends");
    int gone=again.prune([](const std::wstring& path){return path!=L"C:\\a.txt";});
    expect(gone==1&&again.size()==1&&again.items()[0]==L"C:\\c.txt","files that no longer exist are forgotten");
    expect(FileShelf::name(L"C:\\Work\\deck.pptx")==L"deck.pptx"&&FileShelf::folder(L"C:\\Work\\deck.pptx")==L"C:\\Work","name and folder");
    expect(FileShelf::folder(L"C:\\deck.pptx")==L"C:\\"&&FileShelf::name(L"C:\\")==L"C:\\","a drive's root");
    shelf.clear();expect(shelf.empty(),"clear");
}
void notch() {
    NotchSnapshot s;s.open=4;s.shelved=1;
    auto v=presentNotch(s);expect(v.activity==NotchActivity::Shelved&&v.label==L"Added to the shelf","a drop is confirmed in the closed notch");
    s.shelved=3;expect(presentNotch(s).label==L"3 added to the shelf","with how many");
    s.media=s.mediaPlaying=true;s.mediaTitle=L"Song";expect(presentNotch(s).activity==NotchActivity::Shelved,"before what's playing");
    s.focus=FocusPhase::Focus;s.focusRemainingMs=60000;expect(presentNotch(s).activity==NotchActivity::Shelved,"and before focus, for a moment");
    s.doneFeedback=true;expect(presentNotch(s).activity==NotchActivity::Done,"after a completed task");
    expect(describeActivity(NotchActivity::Drop,s).label==L"Drop to keep on the shelf","what dropping will do");

    ScreenArea notch{800,0,1120,44};
    WindowAbove w;w.visible=true;w.bounds={700,0,1300,500};
    expect(coversNotch(w,notch),"an always-on-top window over the notch pushes it down");
    w.bounds={0,0,800,500};expect(!coversNotch(w,notch),"one beside it does not");
    w.bounds={700,44,1300,500};expect(!coversNotch(w,notch),"nor one just below it");
    w.bounds={700,0,1300,500};
    for(int i=0;i<5;++i) {
        WindowAbove other=w;
        if(i==0)other.visible=false;else if(i==1)other.ours=true;else if(i==2)other.cloaked=true;else if(i==3)other.clickThrough=true;else other.transient=true;
        expect(!coversNotch(other,notch),"hidden, own, cloaked, click-through and passing windows are left alone");
    }
}
void media() {
    MediaClock clock;MediaSample s;s.present=s.playing=true;s.title=L"Album";s.canNext=true;
    clock.update(s,1000,0);
    expect(clock.canNext()&&!clock.canPrevious(),"the buttons the app offers");
    s.canPrevious=true;s.canNext=false;clock.update(s,2000,1000);
    expect(clock.canPrevious()&&!clock.canNext(),"follow what it offers now");
    s.playing=false;clock.update(s,2500,1500);
    expect(clock.visible(1500+29000)&&!clock.visible(1500+31000),"paused elsewhere, media leaves after a moment");
    clock.keep(1600);expect(clock.visible(1600+MediaClock::keepCommandedMs-1)&&!clock.visible(1600+MediaClock::keepCommandedMs+1),
        "paused from the notch, it stays so it can be played again");
    clock.update(MediaSample(),3000,2000);expect(!clock.canPrevious()&&!clock.canNext(),"and none when nothing plays");
    clock.keep(2100);expect(!clock.visible(2200),"nothing to keep once the app has closed");
    expect(static_cast<int>(MediaCommand::Toggle)!=static_cast<int>(MediaCommand::Next)&&static_cast<int>(MediaCommand::Previous)!=static_cast<int>(MediaCommand::Next),"distinct commands");
}
}
int main() {
    try {
        shelf();notch();media();
        std::cout<<"PASS: "<<checks<<" shelf checks (file shelf, drop feedback, staying on top, media controls).\n";
        return 0;
    } catch(const std::exception& error){std::cerr<<"FAIL after "<<checks<<": "<<error.what()<<'\n';return 1;}
}

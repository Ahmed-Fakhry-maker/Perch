#include "../src/application/notch_tuck.h"
#include <iostream>
#include <stdexcept>

using namespace dayapp;
namespace {
int checks=0;
void expect(bool value,const char* message) { ++checks;if(!value)throw std::runtime_error(message); }
CoverCandidate window(long left,long top,long right,long bottom,bool sameScreen=true) {
    CoverCandidate w;w.usable=true;w.sameScreen=sameScreen;w.left=left;w.top=top;w.right=right;w.bottom=bottom;return w;
}
// The closed notch on a 1920 x 1080 screen.
const long L=880,T=0,R=1040,B=42;
}
int main() {
    try {
        // Which window covers the notch.
        auto maximized=window(-8,-8,1928,1048),small=window(100,200,900,700),other=window(1920,0,3840,1080,false);
        expect(meets(maximized,L,T,R,B),"a maximized window covers the notch");
        expect(!meets(small,L,T,R,B),"a window lower down does not");
        expect(!meets(window(0,42,1920,1080),L,T,R,B),"a window that only touches the notch's edge does not");
        auto hidden=maximized;hidden.usable=false;
        expect(!meets(hidden,L,T,R,B),"a minimized or cloaked window covers nothing");
        expect(chooseCover(1,maximized,0,{},L,T,R,B)==1,"the window in use covers the notch");
        expect(chooseCover(2,small,1,maximized,L,T,R,B)==0,"a small window in use on the same screen shows the notch again");
        expect(chooseCover(2,other,1,maximized,L,T,R,B)==1,"a window in use on another screen keeps the cover");
        expect(chooseCover(0,{},1,maximized,L,T,R,B)==1,"the desktop or Perch in front keeps the cover");
        expect(chooseCover(0,{},1,hidden,L,T,R,B)==0,"a cover that was minimized lets go");
        expect(chooseCover(2,other,1,small,L,T,R,B)==0,"a cover that moved away lets go");

        NotchTuck tuck;
        tuck.setCovered(true);
        expect(!tuck.away()&&!tuck.covered(),"off, the notch never steps aside");
        tuck.setEnabled(true);
        expect(tuck.away()&&tuck.stripShown(0),"covered, the notch leaves at once and the strip waits");
        expect(!tuck.waiting(0),"nothing runs while the strip waits");

        // The pointer rests on the strip.
        tuck.update(true,false,1000);
        expect(tuck.away()&&tuck.waiting(1000),"a moment on the strip starts the wait");
        tuck.update(true,false,1000+NotchTuck::revealDelay-1);
        expect(tuck.away(),"a pointer sweeping past does not bring it back");
        tuck.update(true,false,1000+NotchTuck::revealDelay);
        expect(!tuck.away()&&!tuck.stripShown(1200),"resting on the strip brings the notch back");
        tuck.update(false,true,1300);
        expect(!tuck.away(),"it stays while the pointer is on it");
        tuck.update(false,false,1400);tuck.update(false,false,1400+NotchTuck::leaveDelay-1);
        expect(!tuck.away(),"it waits a moment after the pointer leaves");
        tuck.update(false,false,1400+NotchTuck::leaveDelay);
        expect(tuck.away()&&!tuck.waiting(2000),"then it steps aside again");

        // A sweep that leaves the strip early is forgotten.
        tuck.update(true,false,3000);tuck.update(false,false,3050);tuck.update(true,false,3100);
        tuck.update(true,false,3100+NotchTuck::revealDelay-1);
        expect(tuck.away(),"leaving the strip restarts the wait");

        // A click on the strip goes on to the window underneath.
        NotchTuck click;click.setEnabled(true);click.setCovered(true);
        click.passedClick(5000);
        expect(!click.stripShown(5000)&&click.waiting(5000),"the strip steps out of the way of the click");
        click.update(true,false,5100);click.update(true,false,5100+NotchTuck::revealDelay);
        expect(click.away(),"the pointer after a click does not bring the notch back");
        expect(click.stripShown(5000+NotchTuck::restDelay),"the strip comes back after a moment");

        // Opening the notch, from a shortcut or a drop, keeps it until it is left.
        NotchTuck open;open.setEnabled(true);open.setCovered(true);
        open.update(false,true,100);
        expect(!open.away(),"an open notch stays");
        open.update(false,false,200);open.update(false,false,200+NotchTuck::leaveDelay);
        expect(open.away(),"closed and left, it steps aside");

        // Something worth seeing shows for a while.
        NotchTuck peek;peek.setEnabled(true);peek.setCovered(true);
        peek.peek(1000,3000);peek.update(false,false,1500);
        expect(!peek.away(),"a peek shows the notch");
        peek.update(false,false,3999);expect(!peek.away(),"for the whole peek");
        peek.update(false,false,4000);expect(peek.away(),"and then it leaves");
        peek.peek(5000,3000);peek.update(false,true,5100);peek.update(false,false,9000);
        expect(!peek.away(),"the pointer on a peeking notch keeps it");
        peek.update(false,false,9000+NotchTuck::leaveDelay);expect(peek.away(),"until it leaves");

        // Uncovered or turned off, everything is forgotten.
        NotchTuck gone;gone.setEnabled(true);gone.setCovered(true);gone.update(true,false,0);
        gone.setCovered(false);
        expect(!gone.away()&&!gone.stripShown(0)&&!gone.waiting(0),"an uncovered notch is simply shown");
        gone.peek(0,1000);expect(!gone.waiting(0),"an uncovered notch needs no peek");
        gone.setCovered(true);gone.setEnabled(false);
        expect(!gone.away()&&!gone.stripShown(0),"turning it off shows the notch");

        // What is worth a peek.
        NotchSnapshot quiet;quiet.open=3;quiet.media=true;
        expect(!worthSeeing(quiet),"music and a count are not worth a peek");
        NotchSnapshot due=quiet;due.duePreview=true;expect(worthSeeing(due),"a task due in five minutes is");
        NotchSnapshot power=quiet;power.power=true;power.powerSeconds=600;expect(!worthSeeing(power),"a shutdown in ten minutes is not");
        power.powerSeconds=60;expect(worthSeeing(power),"its last minute is");
        NotchSnapshot timer=quiet;NotchExtra ended;ended.id=1;ended.level=ExtraLevel::Urgent;timer.extras.push_back(ended);
        expect(worthSeeing(timer),"a timer that ended is");
        timer.extras[0].level=ExtraLevel::Running;expect(!worthSeeing(timer),"a timer that runs is not");

        std::cout<<"PASS: "<<checks<<" notch tuck checks (covering windows, the edge strip, peeks; stand-in windows only).\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<"FAIL after "<<checks<<": "<<error.what()<<"\n";
        return 1;
    }
}

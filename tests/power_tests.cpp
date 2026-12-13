#include "../src/application/power_schedule.h"
#include <iostream>

using namespace dayapp;
namespace {
int checks=0;
void expect(bool value,const char* message) { ++checks;if(!value)throw std::runtime_error(message); }
template<class F> void rejects(F f,const char* message) {
    bool threw=false;try { f(); } catch(const std::exception&) { threw=true; }expect(threw,message);
}
struct FakePower : PowerGateway {
    int reservations=0,starts=0;
    bool failPrepare=false,failStart=false;
    PowerAction action=PowerAction::Shutdown;
    void prepare() override { if(failPrepare)throw std::runtime_error("permission denied");++reservations; }
    void release() noexcept override { --reservations; }
    void start(PowerAction value) override {
        ++starts;if(failStart)throw std::runtime_error("shutdown denied");action=value;
    }
};
}
int main() {
    try {
        FakePower os;PowerSchedule timer(os);
        expect(!timer.active()&&!timer.countingDown(),"starts idle");
        timer.cancel();expect(os.reservations==0&&os.starts==0,"idle cancellation leaves Windows untouched");
        rejects([&]{timer.schedule(PowerAction::Shutdown,100,100);},"reject current time");
        rejects([&]{timer.schedule(PowerAction::Restart,99,100);},"reject past time");
        expect(!timer.active()&&os.reservations==0,"invalid time leaves scheduler idle");
        os.failPrepare=true;
        rejects([&]{timer.schedule(PowerAction::Shutdown,1000,100);},"permission errors reach caller");
        expect(!timer.active(),"permission failure never arms schedule");os.failPrepare=false;
        timer.schedule(PowerAction::Shutdown,1000,100);
        rejects([&]{timer.schedule(PowerAction::Restart,2000,100);},"reject silent replacement");
        expect(timer.active()&&timer.due()==1000&&os.reservations==1,"keeps original action and ownership");
        expect(timer.tick(939,939000u)==PowerTick::None&&os.starts==0,"no early system action");
        timer.tick(940,940000u);expect(timer.countingDown()&&os.starts==0,"final minute stays in-app without a Windows warning");
        timer.tick(945,945000u);timer.tick(999,999000u);expect(os.starts==0,"no OS action before scheduled time");
        timer.cancel();expect(!timer.active()&&os.reservations==0&&os.starts==0,"final-minute cancellation releases schedule without calling Windows");
        timer.tick(1000,1000000u);expect(os.starts==0,"canceled final countdown never executes");
        timer.schedule(PowerAction::Restart,2000,1800);timer.tick(1975,1975000u);
        expect(os.starts==0,"late countdown entry still waits silently");
        expect(timer.tick(2000,2000000u)==PowerTick::HandedToWindows&&os.action==PowerAction::Restart&&os.starts==1,"restart executes at chosen instant");
        timer.tick(2001,2001000u);expect(os.starts==1,"restart submitted only once");
        timer.cancel();
        timer.schedule(PowerAction::Shutdown,3000,2100);int before=os.starts;
        expect(timer.tick(3000,3000000u)==PowerTick::HandedToWindows&&!timer.active()&&os.starts==before+1&&os.action==PowerAction::Shutdown,"exact deadline executes shutdown without an earlier tick");
        before=os.starts;
        timer.schedule(PowerAction::Restart,4000,3100);
        expect(timer.tick(9000,9000000u)==PowerTick::Missed&&!timer.active()&&os.starts==before,"sleep or forward clock jump does not shut down late");
        timer.schedule(PowerAction::Shutdown,10000,9000);timer.tick(8000,8000000u);
        expect(timer.active()&&os.starts==before,"backward clock jump waits for absolute time");
        timer.cancel();expect(os.starts==before&&os.reservations==0,"cancel before final minute leaves Windows untouched");
        timer.schedule(PowerAction::Restart,12000,11000);os.failStart=true;
        timer.tick(11940,11940000u);
        expect(timer.active()&&os.starts==before,"OS initiation deferred until deadline");
        rejects([&]{timer.tick(12000,12000000u);},"OS initiation error reaches caller");
        expect(!timer.active()&&os.reservations==0,"failed initiation disarms and releases ownership");
        before=os.starts;timer.tick(11941,11941000u);expect(os.starts==before,"failed initiation never automatically retries");os.failStart=false;
        timer.schedule(PowerAction::Shutdown,12000,11999);timer.tick(11999,11999000u);
        expect(timer.countingDown()&&os.starts==before,"one-second schedule stays cancellable without OS submission");timer.cancel();
        timer.schedule(PowerAction::Restart,13000,12900);timer.tick(12940,12940000u);
        expect(timer.tick(13000,13000000u)==PowerTick::HandedToWindows&&!timer.active()&&os.reservations==0,"release ownership after handing the action to Windows");
        before=os.starts;timer.cancel();expect(os.starts==before&&os.reservations==0,"finished schedule cancellation leaves Windows untouched");
        timer.schedule(PowerAction::Shutdown,15000,14000);timer.tick(14940,5000);
        expect(timer.tick(50000,6000)==PowerTick::None&&timer.countingDown()&&os.starts==before,"forward clock change retains silent cancellable countdown");
        expect(timer.tick(100,65000)==PowerTick::HandedToWindows&&!timer.active(),"backward clock change does not prolong completed countdown ownership");
        timer.schedule(PowerAction::Restart,16000,15900);timer.tick(15940,0xfffffff0u);
        expect(timer.tick(15941,0x10u)==PowerTick::None&&timer.countingDown(),"uptime counter wrap retains pending countdown");
        expect(timer.tick(16000,59984u)==PowerTick::HandedToWindows&&!timer.active(),"uptime counter wrap still expires countdown");
        timer.schedule(PowerAction::Restart,32503680000LL,100);timer.tick(100,100000u);
        expect(timer.active()&&timer.due()==32503680000LL,"future dates do not overflow 32-bit timeouts");timer.cancel();
        expect(os.reservations==0,"all reservations released");
        std::cout<<"Power schedule: "<<checks<<" checks passed (fake OS; no shutdown or restart).\n";return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
}

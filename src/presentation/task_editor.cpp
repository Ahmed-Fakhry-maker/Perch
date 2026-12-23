#include "task_editor.h"
#include "panel.h"
#include "tool_panel.h"
#include "../platform/task_time.h"
#include <windowsx.h>

namespace dayapp {
namespace {
enum { Title=901, DateCard, TimeField, ReminderField, RepeatField, Important, Save=909, CancelEdit, Complete, Delete=913 };
enum Tab { Today, Tomorrow, NextWeek, NoDate };
constexpr int tabDays[]={0,1,7};
const int reminderOffsets[]={-1,0,5,15,30,60,1440};
const std::vector<std::wstring> reminderNames={L"No reminder",L"At task time",L"5 min before",L"15 min before",L"30 min before",L"1 hour before",L"1 day before"};
constexpr int reminderCount=7;
std::vector<std::wstring> repeatNames() {std::vector<std::wstring> names;for(int i=0;i<RepeatCount;++i)names.push_back(i?repeatName(i):L"Never");return names;}
}
struct TaskEditor::Impl : ui::Panel {
    std::function<void(EditorAction)> act;
    HWND title=nullptr,star=nullptr,date=nullptr,time=nullptr,reminder=nullptr,repeat=nullptr;
    HWND save=nullptr,cancel=nullptr,complete=nullptr,remove=nullptr;
    SYSTEMTIME day{};          // the chosen date; the time is in its own field
    bool scheduled=false,starred=false,warned=false,filling=false,said=false;
    TaskDraft saved;           // as last shown, to notice unsaved changes
    explicit Impl(std::function<void(EditorAction)> action):Panel(L"Perch.TaskEditor",L"New task"),act(std::move(action)){}

    bool compact() const override {return true;}
    HWND first() override {return title;}
    void build() override {
        title=parts.field(Title,L"Task",L"What needs doing?",240,40);
        star=parts.headerButton(Important,ui::Icon::Star,L"Important",true);
        save=parts.action(Save,L"Add task",ui::Parts::Look::Primary);cancel=parts.action(CancelEdit,L"Cancel",ui::Parts::Look::Secondary);
        date=parts.value(DateCard,ui::Icon::Calendar,L"Date",L"None");time=parts.time(TimeField,ui::Icon::Clock,L"Time",L"None");
        reminder=parts.choice(ReminderField,ui::Icon::Alarm,L"Remind me",reminderNames,0);
        repeat=parts.choice(RepeatField,ui::Icon::Sync,L"Repeat",repeatNames(),0);
        complete=parts.action(Complete,L"Complete",ui::Parts::Look::Quiet);remove=parts.action(Delete,L"Delete",ui::Parts::Look::Danger);
        parts.tip(date,L"Open the calendar. The up and down keys change the day");
    }
    int arrange(int width) override {
        namespace c=ui::compact;
        int left=width-208,shared=left-3*c::gap,x=0,index=0,used=0;
        place(title,0,0,left,c::rowHeight);place(star,left-38,6,32,32);
        place(save,left+8,0,120,c::rowHeight);place(cancel,left+136,0,72,c::rowHeight);
        // Each card gets the share of the row that its usual text needs.
        const int shares[]={122,94,146,126};
        for(HWND card:{date,time,reminder,repeat}) {
            used+=shares[index++];int next=MulDiv(shared,used,488)+index*c::gap;
            place(card,x,c::rowStep,next-c::gap-x,c::rowHeight);x=next;
        }
        for(HWND control:{complete,remove})ShowWindow(control,saved.id?SW_SHOWNA:SW_HIDE);
        place(complete,left+8,c::rowStep,120,c::rowHeight);place(remove,left+136,c::rowStep,72,c::rowHeight);
        return c::contentHeight;
    }
    // The tabs are the usual days. The one that matches the chosen date is marked.
    bool header(ui::ToolHeader& header) override {
        header.tabs={L"Today",L"Tomorrow",L"Next week",L"No date"};header.chosen=chosenTab();
        if(saved.id&&!saved.completed)header.buttons={{ui::Icon::Focus,L"Start a focus session for this task"}};
        return true;
    }
    int chosenTab() const {
        if(!scheduled)return NoDate;
        auto distance=dayNumber(day)-dayNumber(localTaskTime(currentTime()));
        for(int i=0;i<3;++i)if(distance==tabDays[i])return i;
        return -1;
    }
    void picked(int tab) override {
        if(tab==ui::firstToolButton)act(EditorAction::Focus);
        else if(tab==NoDate){schedule(false);touched();describe();}
        else if(tab>=0&&tab<NoDate)suggest(tabDays[tab]);
    }
    static int dayNumber(const SYSTEMTIME& t) {return civil::gregorianDay({t.wYear,t.wMonth,t.wDay});}
    // Shows the chosen day everywhere and allows only what a date makes possible.
    void describe() {
        wchar_t text[60]{L"None"};
        SYSTEMTIME now=localTaskTime(currentTime());
        if(scheduled)GetDateFormatEx(L"en-GB",0,&day,day.wYear==now.wYear?L"ddd d MMM":L"d MMM yyyy",text,60,nullptr);
        parts.state(date,text);
        for(HWND control:{time,reminder,repeat})if((IsWindowEnabled(control)!=FALSE)!=scheduled)EnableWindow(control,scheduled);
        ui::headerChanged(window_);
    }
    void complain(const std::wstring& text) {said=!text.empty();say(text,said);}
    // Any change withdraws the last message, so a second Escape always follows the warning it answers.
    void touched() {if(!filling){warned=false;if(said)complain(L"");}}
    void schedule(bool on) {
        scheduled=on;
        if(!on){SendMessageW(reminder,CB_SETCURSEL,0,0);SendMessageW(repeat,CB_SETCURSEL,0,0);}
    }
    void put(const SYSTEMTIME& local) {day=local;filling=true;DateTime_SetSystemtime(time,GDT_VALID,&local);filling=false;}
    static SYSTEMTIME nextHour() {return localTaskTime((currentTime()/3600+1)*3600);}
    SYSTEMTIME chosen() const {
        SYSTEMTIME value=day,clock{};DateTime_GetSystemtime(time,&clock);
        value.wHour=clock.wHour;value.wMinute=clock.wMinute;value.wSecond=clock.wSecond;value.wMilliseconds=0;return value;
    }
    static void setDay(SYSTEMTIME& value,int number) {
        auto next=civil::gregorianDate(number);
        value.wYear=static_cast<WORD>(next.year);value.wMonth=static_cast<WORD>(next.month);value.wDay=static_cast<WORD>(next.day);value.wMilliseconds=0;
    }
    // Keeps the time already chosen. Otherwise today starts at the next full hour and other days at nine.
    void suggest(int days) {
        bool before=scheduled;SYSTEMTIME now=localTaskTime(currentTime()),next=nextHour();
        SYSTEMTIME value=before?chosen():days?SYSTEMTIME{}:next;
        if(!before&&days)value.wHour=9;
        if(!days&&!before&&next.wDay!=now.wDay){value.wHour=23;value.wMinute=59;value.wSecond=0;}
        setDay(value,dayNumber(now)+days);
        put(value);schedule(true);touched();describe();
    }
    void step(int days) {
        if(!scheduled){suggest(days>0?1:0);return;}
        int next=dayNumber(day)+days;if(next<civil::gregorianDay({1971,1,1})||next>civil::gregorianDay({2999,12,31}))return;
        SYSTEMTIME value=chosen();setDay(value,next);put(value);touched();describe();
    }
    void fill(const TaskDraft& value) {
        filling=true;saved=value;starred=value.starred;warned=false;said=false;
        SetWindowTextW(title,value.title.c_str());
        put(value.dueAt?localTaskTime(value.dueAt):nextHour());filling=true;
        schedule(value.dueAt!=0);
        if(value.dueAt) {
            int index=0;for(int i=0;i<reminderCount;++i)if(reminderOffsets[i]==value.reminderMinutes)index=i;
            SendMessageW(reminder,CB_SETCURSEL,index,0);SendMessageW(repeat,CB_SETCURSEL,value.repeat,0);
        }
        parts.state(star,starred?L"on":L"",starred);parts.title(complete,value.completed?L"Reopen":L"Complete");
        parts.title(save,value.id?L"Save changes":L"Add task");parts.tip(title,value.detail);
        SetWindowTextW(window_,value.id?L"Edit task":L"New task");
        filling=false;relayout();describe();
    }
    TaskDraft read() const {
        TaskDraft value=saved;value.title=windowText(title);value.starred=starred;
        value.dueAt=0;value.reminderMinutes=-1;value.repeat=RepeatNone;
        if(scheduled) {
            value.dueAt=taskTimeFromLocal(chosen());
            int choice=selected(reminder);
            value.reminderMinutes=choice>0&&choice<reminderCount?reminderOffsets[choice]:-1;
            value.repeat=std::max(0,selected(repeat));
        }
        return value;
    }
    bool changed() const {
        if(!window_)return false;
        if(windowText(title)!=saved.title||starred!=saved.starred||scheduled!=(saved.dueAt!=0))return true;
        if(!scheduled)return false;
        try {auto now=read();return now.dueAt!=saved.dueAt||now.reminderMinutes!=saved.reminderMinutes||now.repeat!=saved.repeat;}
        catch(const std::exception&){return true;}
    }
    // The first Escape or Back keeps unsaved work and says so. The next one leaves.
    void leave(bool certain) {
        if(!certain&&!warned&&changed()) {
            complain(L"You have unsaved changes. Save them, or press Escape again to leave without saving.");warned=true;return;
        }
        fill(TaskDraft{});ui::closeTool(window_);
    }
    void command(int id,int code) override {
        if((id==Title&&code==EN_CHANGE)||((id==ReminderField||id==RepeatField)&&code==CBN_SELCHANGE)){touched();return;}
        if(code!=BN_CLICKED)return;
        switch(id) {
        case Important:starred=!starred;parts.state(star,starred?L"on":L"",starred);touched();break;
        case DateCard:act(EditorAction::Calendar);break;
        case Save:act(EditorAction::Save);break;
        case CancelEdit:leave(true);break;
        case Complete:act(EditorAction::Complete);break;
        case Delete:act(EditorAction::Delete);break;
        }
    }
    LRESULT message(UINT message,WPARAM,LPARAM l,bool& handled) override {
        if(message==WM_NOTIFY&&reinterpret_cast<NMHDR*>(l)->code==DTN_DATETIMECHANGE){touched();handled=true;}
        else if(message==WM_CLOSE){leave(false);handled=true;}
        return 0;
    }
    bool key(const MSG& message) override {
        HWND focus=GetFocus();bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
        if(message.wParam==VK_ESCAPE){leave(false);return true;}
        if(ctrl&&(message.wParam=='S'||message.wParam==VK_RETURN)){command(Save,BN_CLICKED);return true;}
        if(focus==date&&(message.wParam==VK_UP||message.wParam==VK_DOWN)){step(message.wParam==VK_UP?1:-1);return true;}
        if(message.wParam==VK_RETURN) {
            wchar_t name[20]{};GetClassNameW(focus,name,20);
            if(!_wcsicmp(name,L"Button"))return false; // the button itself
            command(Save,BN_CLICKED);return true;
        }
        if(ctrl&&message.wParam=='A'&&focus==title){SendMessageW(focus,EM_SETSEL,0,-1);return true;}
        return false;
    }
};
TaskEditor::TaskEditor(std::function<void(EditorAction)> act):impl_(new Impl(std::move(act))){}
TaskEditor::~TaskEditor()=default;
HWND TaskEditor::show(HWND parent,const TaskDraft& draft) {
    static_cast<ui::Panel&>(*impl_).show(parent);
    impl_->fill(draft);
    if(!draft.id)impl_->saved=TaskDraft{}; // words that came from elsewhere exist only here
    return resume();
}
HWND TaskEditor::resume() {SendMessageW(impl_->title,EM_SETSEL,impl_->saved.id?0:static_cast<WPARAM>(GetWindowTextLengthW(impl_->title)),-1);return impl_->title;}
HWND TaskEditor::handle() const {return impl_->handle();}
TaskDraft TaskEditor::draft() const {return impl_->read();}
void TaskEditor::setWhen(const SYSTEMTIME& local) {impl_->put(local);impl_->schedule(true);impl_->touched();impl_->describe();}
SYSTEMTIME TaskEditor::when() const {return impl_->handle()&&impl_->scheduled?impl_->chosen():Impl::nextHour();}
TaskId TaskEditor::task() const {return impl_->saved.id;}
bool TaskEditor::unsaved() const {return impl_->changed();}
void TaskEditor::settle() {if(impl_->handle())impl_->fill(TaskDraft{});}
void TaskEditor::clear() {
    if(!impl_->handle()||!impl_->saved.id)return;
    TaskDraft kept;try {kept=impl_->read();}catch(const std::exception&){kept.title=windowText(impl_->title);}
    kept.id=0;kept.completed=false;kept.detail.clear();impl_->fill(kept);
    impl_->saved=TaskDraft{}; // the words are only here now, so treat them as unsaved
}
void TaskEditor::fail(const std::wstring& message) {impl_->complain(message);}
bool TaskEditor::translate(MSG& message) {return impl_->translate(message);}
}

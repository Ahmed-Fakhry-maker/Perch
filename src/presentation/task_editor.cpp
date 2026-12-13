#include "task_editor.h"
#include "theme.h"
#include "motion.h"
#include "tool_panel.h"
#include "../platform/task_time.h"

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

namespace dayapp {
namespace {
enum { Title=901, DateField, TimeField, ReminderField, RepeatField, Important, NoDate, Calendar, Save, CancelEdit, Complete, Focus, Delete, Today, Tomorrow, NextWeek };
const int reminderOffsets[]={-1,0,5,15,30,60,1440};
const wchar_t* reminderNames[]={L"No reminder",L"At task time",L"5 minutes before",L"15 minutes before",L"30 minutes before",L"1 hour before",L"1 day before"};
constexpr int reminderCount=7;
}
struct TaskEditor::Impl {
    std::function<void(EditorAction)> act;
    HWND window=nullptr,title=nullptr,titleLabel=nullptr,dateLabel=nullptr,date=nullptr,timeLabel=nullptr,time=nullptr;
    HWND reminderLabel=nullptr,reminder=nullptr,repeatLabel=nullptr,repeat=nullptr,detail=nullptr,status=nullptr;
    HFONT normal=nullptr,smallFont=nullptr,strong=nullptr;
    HBRUSH canvas=nullptr,surface=nullptr;
    ui::Palette palette;
    ui::HoverFade fades;
    ui::ResponsiveLayout viewport;
    int dpi=96;
    bool scheduled=false,starred=false,warned=false,filling=false;
    TaskDraft saved; // as last shown, to notice unsaved changes
    explicit Impl(std::function<void(EditorAction)> action):act(std::move(action)){}
    ~Impl() {
        if(IsWindow(window))DestroyWindow(window);
        for(HFONT f:{normal,smallFont,strong})if(f)DeleteObject(f);
        if(canvas)DeleteObject(canvas);
        if(surface)DeleteObject(surface);
    }
    int px(int n) const {return MulDiv(n,dpi,96);}
    HWND item(int id) const {return GetDlgItem(window,id);}
    HWND control(const wchar_t* kind,const wchar_t* text,int id,DWORD style=0) {
        HWND child=CreateWindowExW(0,kind,text,WS_CHILD|WS_VISIBLE|style,0,0,0,0,window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),nullptr,nullptr);
        if(!child)throw std::runtime_error("Could not create the task editor.");
        return child;
    }
    void button(const wchar_t* text,int id) {SetWindowSubclass(control(L"BUTTON",text,id,WS_TABSTOP|BS_OWNERDRAW),buttonProcedure,1,reinterpret_cast<DWORD_PTR>(this));}
    static LRESULT CALLBACK buttonProcedure(HWND hwnd,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data) {
        auto self=reinterpret_cast<Impl*>(data);
        if(message==WM_MOUSEMOVE&&!GetPropW(hwnd,L"Perch.Hover")) {
            SetPropW(hwnd,L"Perch.Hover",reinterpret_cast<HANDLE>(1));self->fades.set(hwnd,true);
            TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);
        }
        if(message==WM_MOUSELEAVE){RemovePropW(hwnd,L"Perch.Hover");self->fades.set(hwnd,false);}
        if(message==WM_ERASEBKGND)return 1;
        if(message==WM_NCDESTROY){RemovePropW(hwnd,L"Perch.Hover");RemoveWindowSubclass(hwnd,buttonProcedure,1);}
        return DefSubclassProc(hwnd,message,w,l);
    }
    void fonts() {
        for(HFONT f:{normal,smallFont,strong})if(f)DeleteObject(f);
        auto make=[&](int size,int weight){return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");};
        normal=make(15,FW_NORMAL);smallFont=make(13,FW_NORMAL);strong=make(15,FW_SEMIBOLD);
        for(HWND c=GetWindow(window,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT)) {
            bool quiet=c==titleLabel||c==dateLabel||c==timeLabel||c==reminderLabel||c==repeatLabel||c==detail||c==status;
            SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(quiet?smallFont:normal),TRUE);
        }
        for(HWND combo:{reminder,repeat}){SendMessageW(combo,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),px(26));SendMessageW(combo,CB_SETITEMHEIGHT,0,px(26));}
    }
    void theme() {
        palette=ui::Palette{};palette.update();
        if(canvas)DeleteObject(canvas);
        if(surface)DeleteObject(surface);
        canvas=CreateSolidBrush(palette.canvas);surface=CreateSolidBrush(palette.surface);
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    void controls() {
        dpi=ui::windowDpi(window);
        titleLabel=control(L"STATIC",L"&Task",0);
        title=control(L"EDIT",L"",Title,WS_TABSTOP|ES_AUTOHSCROLL);SendMessageW(title,EM_LIMITTEXT,240,0);
        SendMessageW(title,0x1501 /* EM_SETCUEBANNER */,TRUE,reinterpret_cast<LPARAM>(L"What needs doing?"));
        button(L"Today",Today);button(L"Tomorrow",Tomorrow);button(L"Next week",NextWeek);button(L"Calendar",Calendar);button(L"No date",NoDate);
        dateLabel=control(L"STATIC",L"&Date",0);
        date=control(DATETIMEPICK_CLASSW,L"Task date",DateField,WS_TABSTOP|DTS_SHORTDATEFORMAT);
        SYSTEMTIME range[2]{};range[0].wYear=1971;range[0].wMonth=range[0].wDay=1;range[1].wYear=2999;range[1].wMonth=12;range[1].wDay=31;
        DateTime_SetRange(date,GDTR_MIN|GDTR_MAX,range);
        // The ANSI message also works on Unicode controls and gives an exact 24-hour time.
        SendMessageA(date,DTM_SETFORMATA,0,reinterpret_cast<LPARAM>("yyyy-MM-dd"));
        timeLabel=control(L"STATIC",L"T&ime",0);
        time=control(DATETIMEPICK_CLASSW,L"Task time",TimeField,WS_TABSTOP|DTS_TIMEFORMAT|DTS_UPDOWN);
        SendMessageA(time,DTM_SETFORMATA,0,reinterpret_cast<LPARAM>("HH:mm:ss"));
        reminderLabel=control(L"STATIC",L"&Reminder",0);
        reminder=control(L"COMBOBOX",L"",ReminderField,WS_TABSTOP|CBS_DROPDOWNLIST);
        for(auto name:reminderNames)SendMessageW(reminder,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
        repeatLabel=control(L"STATIC",L"Re&peat",0);
        repeat=control(L"COMBOBOX",L"",RepeatField,WS_TABSTOP|CBS_DROPDOWNLIST);
        for(int i=0;i<RepeatCount;++i)SendMessageW(repeat,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(repeatName(i)));
        button(L"Important",Important);
        detail=control(L"STATIC",L"",0,SS_NOPREFIX);status=control(L"STATIC",L"",0,SS_NOPREFIX);
        button(L"Save task",Save);button(L"Cancel",CancelEdit);
        button(L"Complete",Complete);button(L"Start focus",Focus);button(L"Delete",Delete);
        theme();fonts();viewport.attach(window,[this]{layout();});
    }
    void layout() {
        RECT r{};GetClientRect(window,&r);int w=MulDiv(r.right,96,dpi),content=w-40;
        bool narrow=content<380,existing=saved.id!=0;
        int detailHeight=windowText(detail).empty()?0:ui::wrappedTextHeight(detail,dpi,content,20)+6;
        int statusHeight=windowText(status).empty()?0:ui::wrappedTextHeight(status,dpi,content,20)+8;
        int fields=scheduled?narrow?276:144:0;
        int minimum=82+(narrow?98:54)+fields+54+detailHeight+statusHeight+50+(existing?44:0);
        viewport.begin(window,dpi,minimum);
        auto place=[&](int x,int y,int width,int height,HWND c){viewport.place(c,20+x,y,width,height);};
        int y=4;
        place(2,y,content,20,titleLabel);place(13,y+35,content-26,22,title);y+=78;
        // Suggested days, then the full calendar.
        int shown=scheduled?5:4,columns=narrow?3:shown,gap=8,cell=(content-gap*(columns-1))/columns,index=0;
        for(int id:{Today,Tomorrow,NextWeek,Calendar,NoDate}) {
            ShowWindow(item(id),id!=NoDate||scheduled?SW_SHOWNA:SW_HIDE);
            if(id==NoDate&&!scheduled)continue;
            place((index%columns)*(cell+gap),y+(index/columns)*44,cell,36,item(id));++index;
        }
        y+=((index-1)/columns)*44+54;
        for(HWND c:{dateLabel,date,timeLabel,time,reminderLabel,reminder,repeatLabel,repeat})ShowWindow(c,scheduled?SW_SHOWNA:SW_HIDE);
        if(scheduled) {
            int half=narrow?content:(content-12)/2;
            auto field=[&](HWND name,HWND value,bool right,bool combo) {
                int x=right&&!narrow?half+12:0;
                place(x+2,y,half,20,name);
                if(combo)place(x,y+24,half,220,value);else place(x+9,y+31,half-18,24,value);
                if(right||narrow)y+=68;
            };
            field(dateLabel,date,false,false);field(timeLabel,time,true,false);
            field(reminderLabel,reminder,false,true);field(repeatLabel,repeat,true,true);
            y+=4;
        }
        place(0,y,narrow?content:150,38,item(Important));y+=54;
        place(2,y,content,std::max(1,detailHeight-6),detail);ShowWindow(detail,detailHeight?SW_SHOWNA:SW_HIDE);y+=detailHeight;
        place(2,y,content,std::max(1,statusHeight-8),status);ShowWindow(status,statusHeight?SW_SHOWNA:SW_HIDE);y+=statusHeight;
        int third=(content-16)/3;
        place(0,y,content-third-8,44,item(Save));place(content-third,y,third,44,item(CancelEdit));y+=56;
        index=0;
        for(int id:{Complete,Focus,Delete}) {
            ShowWindow(item(id),existing?SW_SHOWNA:SW_HIDE);
            if(existing)place(index++*(third+8),y,third,36,item(id));
        }
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    void setText(HWND control,const std::wstring& text) {if(windowText(control)!=text)SetWindowTextW(control,text.c_str());}
    void say(const std::wstring& message) {
        if(windowText(status)==message)return;
        SetWindowTextW(status,message.c_str());layout();
        if(!message.empty())NotifyWinEvent(EVENT_SYSTEM_ALERT,status,OBJID_CLIENT,CHILDID_SELF);
    }
    // Any change withdraws the last message, so a second Escape always follows the warning it answers.
    void touched() {if(!filling){warned=false;say(L"");}}
    void schedule(bool on) {
        scheduled=on;
        if(!on){SendMessageW(reminder,CB_SETCURSEL,0,0);SendMessageW(repeat,CB_SETCURSEL,0,0);}
    }
    void put(const SYSTEMTIME& local) {filling=true;DateTime_SetSystemtime(date,GDT_VALID,&local);DateTime_SetSystemtime(time,GDT_VALID,&local);filling=false;}
    static SYSTEMTIME nextHour() {return localTaskTime((currentTime()/3600+1)*3600);}
    SYSTEMTIME chosen() const {
        SYSTEMTIME day{},clock{};DateTime_GetSystemtime(date,&day);DateTime_GetSystemtime(time,&clock);
        day.wHour=clock.wHour;day.wMinute=clock.wMinute;day.wSecond=clock.wSecond;day.wMilliseconds=0;return day;
    }
    // Keeps the time already chosen. Otherwise today starts at the next full hour and other days at nine.
    void suggest(int days) {
        bool before=scheduled;SYSTEMTIME clock=chosen(),now=localTaskTime(currentTime()),next=nextHour();
        auto day=civil::gregorianDate(civil::gregorianDay({now.wYear,now.wMonth,now.wDay})+days);
        SYSTEMTIME value=before?clock:days?SYSTEMTIME{}:next;
        if(!before&&days)value.wHour=9;
        if(!days&&!before&&next.wDay!=now.wDay){value.wHour=23;value.wMinute=59;value.wSecond=0;}
        value.wYear=static_cast<WORD>(day.year);value.wMonth=static_cast<WORD>(day.month);value.wDay=static_cast<WORD>(day.day);value.wMilliseconds=0;
        put(value);schedule(true);touched();layout();SetFocus(time);
    }
    void fill(const TaskDraft& value) {
        filling=true;saved=value;starred=value.starred;warned=false;
        SetWindowTextW(title,value.title.c_str());
        put(value.dueAt?localTaskTime(value.dueAt):nextHour());filling=true;
        schedule(value.dueAt!=0);
        if(value.dueAt) {
            int index=0;for(int i=0;i<reminderCount;++i)if(reminderOffsets[i]==value.reminderMinutes)index=i;
            SendMessageW(reminder,CB_SETCURSEL,index,0);SendMessageW(repeat,CB_SETCURSEL,value.repeat,0);
        }
        setText(detail,value.detail);SetWindowTextW(status,L"");setText(item(Important),starred?L"Important: on":L"Important");setText(item(Complete),value.completed?L"Reopen":L"Complete");
        setText(item(Save),value.id?L"Save changes":L"Add task");
        EnableWindow(item(Focus),!value.completed);
        SetWindowTextW(window,value.id?L"Edit task":L"New task");
        filling=false;viewport.scrollTo(0);layout();
    }
    TaskDraft read() const {
        TaskDraft value=saved;value.title=windowText(title);value.starred=starred;
        value.dueAt=0;value.reminderMinutes=-1;value.repeat=RepeatNone;
        if(scheduled) {
            value.dueAt=taskTimeFromLocal(chosen());
            int choice=static_cast<int>(SendMessageW(reminder,CB_GETCURSEL,0,0));
            value.reminderMinutes=choice>0&&choice<reminderCount?reminderOffsets[choice]:-1;
            value.repeat=std::max(0,static_cast<int>(SendMessageW(repeat,CB_GETCURSEL,0,0)));
        }
        return value;
    }
    bool changed() const {
        if(!window)return false;
        if(windowText(title)!=saved.title||starred!=saved.starred||scheduled!=(saved.dueAt!=0))return true;
        if(!scheduled)return false;
        try {auto now=read();return now.dueAt!=saved.dueAt||now.reminderMinutes!=saved.reminderMinutes||now.repeat!=saved.repeat;}
        catch(const std::exception&){return true;}
    }
    // The first Escape or Back keeps unsaved work and says so. The next one leaves.
    void leave(bool certain) {
        if(!certain&&!warned&&changed()) {
            say(L"You have unsaved changes. Save them, or press Escape again to leave without saving.");warned=true;return;
        }
        fill(TaskDraft{});ui::closeTool(window);
    }
    void command(int id) {
        switch(id) {
        case Today:suggest(0);break;case Tomorrow:suggest(1);break;case NextWeek:suggest(7);break;
        case NoDate:schedule(false);touched();layout();SetFocus(title);break;
        case Important:starred=!starred;touched();setText(item(Important),starred?L"Important: on":L"Important");InvalidateRect(item(Important),nullptr,FALSE);break;
        case Save:act(EditorAction::Save);break;
        case CancelEdit:leave(true);break;
        case Calendar:act(EditorAction::Calendar);break;
        case Complete:act(EditorAction::Complete);break;
        case Focus:act(EditorAction::Focus);break;
        case Delete:act(EditorAction::Delete);break;
        }
    }
    void drawButton(const DRAWITEMSTRUCT& raw) {
        ui::Buffered buffer(raw.hDC,raw.rcItem);HDC dc=buffer.dc();RECT r=raw.rcItem;
        int id=static_cast<int>(raw.CtlID);bool pressed=(raw.itemState&ODS_SELECTED)!=0,disabled=(raw.itemState&ODS_DISABLED)!=0;
        double heat=disabled?0:fades.value(raw.hwndItem);
        bool primary=id==Save,on=id==Important&&starred;
        ui::fill(dc,r,palette.canvas);
        COLORREF back=disabled?palette.disabledSurface:primary?pressed?palette.accentPressed:ui::blend(palette.accent,palette.accentHover,heat):
            pressed?palette.selected:ui::blend(on?palette.selected:palette.surface,palette.hover,heat);
        bool inverted=palette.highContrast&&(pressed||heat>.5||on);
        COLORREF fore=disabled?palette.muted:primary||inverted?palette.accentText:id==Delete?palette.danger:id==NoDate||id==CancelEdit?palette.muted:palette.text;
        ui::rounded(dc,r,static_cast<float>(px(primary||id==CancelEdit?13:10)),back,primary?back:palette.line,!primary);
        std::wstring text=id==Important?L"Important":windowText(raw.hwndItem);
        if(id==Important||(id==Calendar&&r.right>=px(100))) {
            auto glyph=id==Important?ui::Icon::Star:ui::Icon::Calendar;COLORREF tint=on&&!inverted?palette.important:fore;
            HDC measure=dc;auto old=SelectObject(measure,id==Important?normal:smallFont);SIZE size{};GetTextExtentPoint32W(measure,text.c_str(),static_cast<int>(text.size()),&size);SelectObject(measure,old);
            int total=size.cx+px(22),x=std::max(px(6),(static_cast<int>(r.right)-total)/2);
            ui::icon(dc,glyph,static_cast<float>(x),static_cast<float>((r.bottom-px(16))/2),static_cast<float>(px(16)),tint,on);r.left=x+px(22);
            ui::label(dc,text,r,id==Important?normal:smallFont,fore);r=raw.rcItem;
        } else ui::label(dc,text,r,primary?strong:id==CancelEdit?normal:smallFont,fore,DT_CENTER);
        if((raw.itemState&ODS_FOCUS)&&!(SendMessageW(raw.hwndItem,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS)) {
            InflateRect(&r,-px(2),-px(2));ui::outlined(dc,r,static_cast<float>(px(9)),primary?palette.accentText:palette.accent,static_cast<float>(std::max(2,px(2))));
        }
    }
    void paint(HDC dc) {
        // Rounded fields around the borderless native ones.
        auto around=[&](HWND control,int left,int top,int right,int bottom) {
            if(!(GetWindowLongPtrW(control,GWL_STYLE)&WS_VISIBLE))return;
            RECT r{};GetWindowRect(control,&r);MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&r),2);
            r.left-=px(left);r.top-=px(top);r.right+=px(right);r.bottom+=px(bottom);bool focused=GetFocus()==control;
            ui::rounded(dc,r,static_cast<float>(px(11)),palette.surface,focused?palette.accent:palette.line);
            if(focused)ui::outlined(dc,r,static_cast<float>(px(11)),palette.accent,static_cast<float>(std::max(2,px(2))));
        };
        around(title,13,11,13,11);around(date,9,6,9,6);around(time,9,6,9,6);
    }
    LRESULT dispatch(UINT message,WPARAM w,LPARAM l) {
        switch(message) {
        case WM_CREATE:controls();return 0;
        case WM_SIZE:if(status)layout();return 0;
        case WM_DPICHANGED:{dpi=HIWORD(w);fonts();auto r=reinterpret_cast<RECT*>(l);SetWindowPos(window,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);layout();return 0;}
        case WM_SETTINGCHANGE:case WM_THEMECHANGED:theme();return 0;
        case WM_COMMAND:
            if(HIWORD(w)==EN_SETFOCUS||HIWORD(w)==EN_KILLFOCUS)InvalidateRect(window,nullptr,FALSE);
            else if(LOWORD(w)==Title&&HIWORD(w)==EN_CHANGE)touched();
            else if((LOWORD(w)==ReminderField||LOWORD(w)==RepeatField)&&HIWORD(w)==CBN_SELCHANGE)touched();
            else if(HIWORD(w)==BN_CLICKED&&LOWORD(w)>=Important)command(LOWORD(w));
            return 0;
        case WM_NOTIFY:{
            auto header=reinterpret_cast<NMHDR*>(l);
            if(header->code==DTN_DATETIMECHANGE)touched();
            if(header->code==NM_SETFOCUS||header->code==NM_KILLFOCUS)InvalidateRect(window,nullptr,FALSE);
            return 0;}
        case WM_DRAWITEM:drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l));return TRUE;
        case WM_CTLCOLORSTATIC:{auto dc=reinterpret_cast<HDC>(w);SetTextColor(dc,reinterpret_cast<HWND>(l)==status?palette.danger:palette.muted);SetBkColor(dc,palette.canvas);return reinterpret_cast<LRESULT>(canvas);}
        case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:{auto dc=reinterpret_cast<HDC>(w);SetTextColor(dc,palette.text);SetBkColor(dc,palette.surface);return reinterpret_cast<LRESULT>(surface);}
        case WM_PAINT:{PAINTSTRUCT state{};HDC dc=BeginPaint(window,&state);{ui::Buffered buffer(dc,state.rcPaint);ui::fill(buffer.dc(),state.rcPaint,palette.canvas);paint(buffer.dc());}EndPaint(window,&state);return 0;}
        case WM_ERASEBKGND:return 1;
        case WM_CLOSE:leave(false);return 0;
        case WM_NCDESTROY:SetWindowLongPtrW(window,GWLP_USERDATA,0);window=nullptr;return 0;
        }
        return DefWindowProcW(window,message,w,l);
    }
    static LRESULT CALLBACK procedure(HWND hwnd,UINT message,WPARAM w,LPARAM l) {
        auto self=reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(message==WM_NCCREATE){self=static_cast<Impl*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);self->window=hwnd;SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
        if(!self)return DefWindowProcW(hwnd,message,w,l);
        try {return self->dispatch(message,w,l);}
        catch(const std::exception& error) {
            if(message==WM_CREATE)return -1;
            try {self->say(fromUtf8(error.what()));}catch(...){}
            return 0;
        }
    }
};
TaskEditor::TaskEditor(std::function<void(EditorAction)> act):impl_(new Impl(std::move(act))){}
TaskEditor::~TaskEditor()=default;
HWND TaskEditor::show(HWND parent,const TaskDraft& draft) {
    if(!IsWindow(impl_->window))ui::createTool(parent,L"Perch.TaskEditor",L"Task",Impl::procedure,impl_.get());
    impl_->fill(draft);
    if(!draft.id)impl_->saved=TaskDraft{}; // words that came from elsewhere exist only here
    return resume();
}
HWND TaskEditor::resume() {SendMessageW(impl_->title,EM_SETSEL,impl_->saved.id?0:static_cast<WPARAM>(GetWindowTextLengthW(impl_->title)),-1);return impl_->title;}
HWND TaskEditor::handle() const {return impl_->window;}
TaskDraft TaskEditor::draft() const {return impl_->read();}
void TaskEditor::setWhen(const SYSTEMTIME& local) {impl_->put(local);impl_->schedule(true);impl_->touched();impl_->layout();}
SYSTEMTIME TaskEditor::when() const {return impl_->window&&impl_->scheduled?impl_->chosen():Impl::nextHour();}
TaskId TaskEditor::task() const {return impl_->saved.id;}
bool TaskEditor::unsaved() const {return impl_->changed();}
void TaskEditor::settle() {if(impl_->window)impl_->fill(TaskDraft{});}
void TaskEditor::clear() {
    if(!impl_->window||!impl_->saved.id)return;
    TaskDraft kept;try {kept=impl_->read();}catch(const std::exception&){kept.title=windowText(impl_->title);}
    kept.id=0;kept.completed=false;kept.detail.clear();impl_->fill(kept);
    impl_->saved=TaskDraft{}; // the words are only here now, so treat them as unsaved
}
void TaskEditor::fail(const std::wstring& message) {impl_->say(message);}
bool TaskEditor::translate(MSG& message) {
    if(!ui::belongsTo(impl_->window,message)||message.message!=WM_KEYDOWN)return false;
    HWND focus=GetFocus();bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
    if(ui::droppedDown(focus))return false;
    if(message.wParam==VK_ESCAPE){impl_->leave(false);return true;}
    if(ctrl&&(message.wParam=='S'||message.wParam==VK_RETURN)){impl_->command(Save);return true;}
    if(message.wParam==VK_RETURN) {
        wchar_t name[20]{};GetClassNameW(focus,name,20);
        if(!_wcsicmp(name,L"Button"))SendMessageW(focus,BM_CLICK,0,0);else impl_->command(Save);
        return true;
    }
    if(ctrl&&message.wParam=='A'&&focus==impl_->title){SendMessageW(focus,EM_SETSEL,0,-1);return true;}
    return false;
}
}

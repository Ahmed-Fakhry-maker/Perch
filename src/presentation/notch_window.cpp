#include "notch_window.h"
#include "bird.h"
#include "bird_drag.h"
#include "theme.h"
#include "logo.h"
#include "motion.h"
#include "compact_parts.h"
#include "dissolve.h"
#include "tool_panel.h"
#include "../application/notch_tuck.h"
#include "../domain/slide.h"
#include "../domain/dock_model.h" // glassShade, shared with the dock
#include "../domain/quick_capture.h"
#include "../platform/task_time.h"
#include <commctrl.h>
#include <shellapi.h>
#include <windowsx.h>
#include <imm.h>
#include <ole2.h>
#include <dwmapi.h>
#include <map>

namespace dayapp {
namespace {
const wchar_t* backdropClass=L"Perch.NotchBackdrop";
const wchar_t* contentClass=L"Perch.Notch";
const wchar_t* edgeClass=L"Perch.NotchEdge";
enum class View { Closed, Tasks, Capture, Categories, Search, Tool };
enum Id { Main=3001, MiniAdd, Close, ShowTasks, Entry=3006, EntryAdd, Undo=3009,
          When, Important, Remind, AssistA, AssistB, AssistC, Keep, Add, Existing, Anyway,
          AllFeatures=3026, Quit, Find=3030, Back, Pin, Details,
          MediaInfo=3035, MediaPrevious, MediaToggle, MediaNext, OpenSearch,
          Check=3050, Title=3060, Star=3070, Activity=3080, Tile=3100, Result=3120, CategoryTab=3130, ListTab=3140, ToolTab=3150, MoreResults=3160,
          ToolButton=3170, ListTrack=3180 };
enum Timer { Feedback=2, RowDone, Parse, Notice, Pointer, Tuck, HoverLeave };
constexpr double seeThroughOpacity=.15;
constexpr int closedLimit=388; // the closed notch never gets wider
// The task view: what you type and two shortcuts on the left, three tasks on the right.
constexpr int maxRows=3,listCountTotal=5,maxShortcuts=2,entryWidth=236,taskX=252,taskHeight=32,chipHeight=28,maxToolButtons=2;
constexpr int mediaTitleWidth=180;
constexpr int maxTiles=7,maxTabs=8;
constexpr int resultColumns=3,resultRows=2,resultTop=22,resultStep=38,resultHeight=36; // tools, settings and tasks beside each other
const std::pair<ui::Icon,const wchar_t*> categoryNames[notchCategories]={{ui::Icon::Task,L"Tasks"},{ui::Icon::Clock,L"Day"},{ui::Icon::Prayer,L"Prayer"},
    {ui::Icon::Folder,L"Files"},{ui::Icon::Window,L"PC"},{ui::Icon::Settings,L"Settings"}};
const wchar_t* const resultNames[resultColumns]={L"Tools",L"Settings",L"Tasks"};
struct ListName { Filter filter; const wchar_t* name; const wchar_t* nothing; const wchar_t* hint; }; // the last two when it is empty
const ListName listNames[]={{Filter::All,L"All",L"You're all caught up",L"Type a task and press Enter"},
    {Filter::Today,L"Today",L"Nothing due today",L"Overdue tasks show here too"},{Filter::Upcoming,L"Upcoming",L"Nothing planned",L"Tasks with a later date show here"},
    {Filter::Important,L"Important",L"Nothing starred",L"Star a task to keep it here"},{Filter::Completed,L"Completed",L"Nothing completed yet",L"Finished tasks show here"}};
int listCount(const Counts& counts,Filter filter) {
    switch(filter) {
    case Filter::Today:return counts.today;case Filter::Upcoming:return counts.upcoming;
    case Filter::Important:return counts.important;case Filter::Completed:return counts.completed;
    default:return counts.active;
    }
}

// The notch's own names for the shared colors.
struct Shell {
    COLORREF charcoal=0,slate=0,mist=0,silver=0,seafoam=0,amber=0,salmon=0,border=0,divider=0,ink=0,greenChip=0,amberChip=0,disabled=0;
    bool highContrast=false,light=false,glass=false;
    ui::Palette p; // for the shared parts
    Shell(){update();}
    void update() {
        p=ui::Palette();p.update();
        highContrast=p.highContrast;light=!p.highContrast&&!p.dark;glass=p.glass;
        charcoal=p.canvas;slate=p.field;mist=p.text;silver=p.muted;seafoam=p.accent;ink=p.accentText;
        amber=p.important;salmon=p.danger;border=p.edge;divider=p.divider;disabled=p.disabledText;
        // In high contrast a chip is an outline, so its text stays readable.
        greenChip=p.highContrast?p.canvas:p.selected;amberChip=p.importantField;
    }
};
// A flat top edge, two concave shoulders and round bottom corners, or an inset capsule.
void outline(Gdiplus::GraphicsPath& path,float w,float h,float shoulder,float radius,bool capsule) {
    if(capsule) {
        float d=std::min(radius*2,std::min(w,h));
        path.AddArc(0.f,0.f,d,d,180.f,90.f);path.AddArc(w-d,0.f,d,d,270.f,90.f);
        path.AddArc(w-d,h-d,d,d,0.f,90.f);path.AddArc(0.f,h-d,d,d,90.f,90.f);
    } else {
        float s=shoulder,d=std::min(radius*2,h);
        path.AddLine(0.f,0.f,w,0.f);
        path.AddArc(w-s,0.f,2*s,2*s,270.f,-90.f);
        path.AddArc(w-s-d,h-d,d,d,0.f,90.f);
        path.AddArc(s,h-d,d,d,90.f,90.f);
        path.AddArc(-s,0.f,2*s,2*s,0.f,-90.f);
    }
    path.CloseFigure();
}
// The open track that progress follows: down the left, along the bottom and up the right.
std::vector<Gdiplus::PointF> track(float w,float h,float shoulder,float radius,float inset,bool capsule) {
    Gdiplus::GraphicsPath path;
    float s=(capsule?0:shoulder)+inset,r=std::max(1.f,radius-inset),b=h-inset,top=capsule?radius:shoulder+inset;
    path.AddLine(s,top,s,std::max(top,b-r));
    path.AddArc(s,b-2*r,2*r,2*r,180.f,-90.f);
    path.AddArc(w-s-2*r,b-2*r,2*r,2*r,90.f,-90.f);
    path.AddLine(w-s,std::max(top,b-r),w-s,top);
    path.Flatten(nullptr,.25f);
    std::vector<Gdiplus::PointF> points(path.GetPointCount());
    if(!points.empty())path.GetPathPoints(points.data(),static_cast<INT>(points.size()));
    return points;
}
std::vector<Gdiplus::PointF> portion(const std::vector<Gdiplus::PointF>& points,double fraction) {
    auto distance=[](Gdiplus::PointF a,Gdiplus::PointF b){return std::hypot(b.X-a.X,b.Y-a.Y);};
    double total=0;
    for(std::size_t i=1;i<points.size();++i)total+=distance(points[i-1],points[i]);
    double left=total*std::max(0.,std::min(1.,fraction));
    std::vector<Gdiplus::PointF> result;
    if(points.empty())return result;
    result.push_back(points[0]);
    for(std::size_t i=1;i<points.size()&&left>0;++i) {
        double step=distance(points[i-1],points[i]);
        if(step<=0)continue;
        float t=static_cast<float>(std::min(1.,left/step));
        result.push_back({points[i-1].X+(points[i].X-points[i-1].X)*t,points[i-1].Y+(points[i].Y-points[i-1].Y)*t});
        left-=step;
    }
    return result;
}
}

struct NotchWindow::Impl {
    NotchHost& host;
    HWND backdrop=nullptr,content=nullptr,entry=nullptr,finder=nullptr,tooltip=nullptr,prior=nullptr;
    HWND lastFocus=nullptr; // the control that had the keyboard when the notch was last left
    int privacy=0;          // NotchSnapshot::Privacy: who is using the microphone or camera
    int bird=0; // BirdMood, at the left of the closed notch
    // The bird dragged down to the dock: pressed on it, moved far enough to be a drag, and where the press began.
    bool birdPress=false,birdDragging=false;
    POINT birdAt{};
    BirdDrag birdDrag;
    bool markless=false; // drawing the closed notch with the bird in place of Perch's mark
    bool lyrics=false; // the closed notch shows the lyric being sung
    HFONT normal=nullptr,smallFont=nullptr,smallStrong=nullptr,strong=nullptr;
    HBRUSH shellBrush=nullptr,entryBrush=nullptr;
    Shell shell;
    View view=View::Closed;
    bool on=false,temporary=false,capsule=false,refreshing=false,activating=false;
    bool watching=false,seeThrough=false;
    SeeThrough peek;
    // Hide behind windows (NotchTuck): the window that covers the closed notch, and the strip that brings it back.
    NotchTuck tuck;
    HWND cover=nullptr,strip=nullptr;
    RECT stripAt{};
    bool tuckTimer=false,alerting=false,wasTucked=false; // wasTucked: what the windows last showed
    // Open on hover: when the pointer came to rest on the closed notch, whether hovering opened it, and when the pointer left.
    static constexpr std::uint64_t hoverDelay=350,hoverLeaveDelay=450;
    std::uint64_t hoverSince=0,hoverAway=0;
    bool hoverOpened=false;
    // Stepping aside and coming back, the closed notch slides through the top edge: how much of it shows, how far
    // above its place it is, and whether it went out of sight to step aside.
    Slide slide;
    double slideStart=0,slideShown=1;
    bool sliding=false,slidAway=false;
    int slideShift=0;
    UINT stripPress=0; // the button pressed on the strip, until it is released
    std::vector<HWINEVENTHOOK> coverHooks;
    HMONITOR monitor=nullptr;
    int dpi=96,anchorX=0,anchorY=0;
    // Body sizes in DIPs, without shoulders.
    double width=160,height=42,fromWidth=160,fromHeight=42;
    int targetWidth=160,targetHeight=42,contentWidth=160;
    double animationStart=0,animationLength=0;
    double alpha=1;
    bool leaving=false; // the open layout is fading out while the shape closes
    // One surface is reused for every frame, sized for the largest shape so far.
    HDC surface=nullptr;
    HBITMAP surfaceBitmap=nullptr;
    HGDIOBJ surfaceOld=nullptr;
    void* surfaceBits=nullptr;
    int surfaceWidth=0,surfaceHeight=0;
    RECT appliedRegion{};
    ui::HoverFade fades;
    NotchView compact;
    std::map<int,std::wstring> tooltipText; // hints that change
    Counts counts;
    std::vector<Task> rows;
    Filter filter=Filter::All;
    int first=0,wheel=0,total=0; // first task shown, and how many the list holds
    HWND tool=nullptr;           // the last tool opened here, shown while view is Tool
    int toolFeature=0; // its entry in the feature list, or 0 for a tool of its own such as the task editor
    std::vector<NotchFeature> toolTabs; // the tools of the same category
    ui::ToolHeader ownHeader;           // or the tool's own tabs and buttons
    bool headerIsOwn=false;
    int toolTabOffset=0,categoryOffset=0,listOffset=0; // how far a row of tabs is scrolled where it does not fit
    View toolBack=View::Tasks,searchBack=View::Categories;
    std::uint64_t resumeUntil=0; // a click elsewhere keeps the tool ready for a short while
    NotchCategory category=NotchCategory::Tasks; // the one shown, and the first one next time
    std::vector<NotchFeature> features,foundFeatures[2]; // every feature; the tools and the settings that match
    std::vector<Task> foundTasks;                        // only the ones in view
    int foundCount[resultColumns]{},foundFirst[resultColumns]{},bestResult=0;
    bool finding=false;
    ui::Parts parts;             // tabs, tiles, rows and header buttons
    ui::Dissolve dissolve;
    int hiddenFocus=0;           // the tab that had the keyboard before a message took its place
    TaskId justCompleted=0;
    std::vector<NotchView> activities;
    struct Shortcut { NotchView view; bool idle; };
    std::vector<Shortcut> shortcuts; // what runs now, or a way to start it, under the task field
    std::wstring saveProblem;        // why the typed task was not saved
    // What another app plays, with its own row of controls in the open task view.
    bool media=false,mediaPlaying=false,canPrevious=false,canNext=false;
    NotchView mediaView;
    // Files dragged over the notch.
    bool dropHover=false;
    IDropTarget* dropTarget=nullptr;
    std::wstring message;
    bool messageIsError=false;
    // Quick capture
    capture::Options options;
    capture::Suggestion suggestion;
    bool literal=false,remind=false;
    std::int64_t due=0;
    std::wstring problem;
    TaskId duplicate=0;
    bool duplicateChecked=false;

    explicit Impl(NotchHost& owner):host(owner){shell.update();}
    ~Impl() {
        ui::Motion::shared().stop(this);ui::Motion::shared().stop(&slide);releaseSurface();hookCovers(false);
        for(HWND part:{content,backdrop,strip})if(part&&dropTarget)RevokeDragDrop(part);
        if(strip){SetWindowLongPtrW(strip,GWLP_USERDATA,0);DestroyWindow(strip);}
        if(dropTarget)dropTarget->Release();
        if(content){SetWindowLongPtrW(content,GWLP_USERDATA,0);DestroyWindow(content);}
        if(backdrop){SetWindowLongPtrW(backdrop,GWLP_USERDATA,0);DestroyWindow(backdrop);}
        destroyFonts();
        if(shellBrush)DeleteObject(shellBrush);
        if(entryBrush)DeleteObject(entryBrush);
    }
    void releaseSurface() {
        if(surface){SelectObject(surface,surfaceOld);DeleteDC(surface);}
        if(surfaceBitmap)DeleteObject(surfaceBitmap);
        surface=nullptr;surfaceBitmap=nullptr;surfaceBits=nullptr;surfaceWidth=surfaceHeight=0;
    }
    bool ensureSurface(int w,int h) {
        if(surface&&w<=surfaceWidth&&h<=surfaceHeight)return true;
        w=std::max(w,surfaceWidth);h=std::max(h,surfaceHeight);releaseSurface();
        BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
        surface=CreateCompatibleDC(nullptr);
        surfaceBitmap=surface?CreateDIBSection(surface,&info,DIB_RGB_COLORS,&surfaceBits,nullptr,0):nullptr;
        if(!surfaceBitmap){if(surface)DeleteDC(surface);surface=nullptr;return false;}
        surfaceOld=SelectObject(surface,surfaceBitmap);surfaceWidth=w;surfaceHeight=h;return true;
    }
    void setAlpha(double value) {
        value=std::max(0.,std::min(1.,value));
        if(std::abs(value-alpha)<.002)return;
        alpha=value;applyAlpha();
    }
    double opacity() const {return seeThrough?seeThroughOpacity:1;}
    // The glass theme: Windows blurs the screen behind the backdrop, the backdrop shades it lightly with neutral gray,
    // and the interior lets the canvas color through, so only text, fields and buttons cover the glass.
    bool blurred=false,shaped=false; // Windows blurs behind the backdrop, and the backdrop is cut to the notch's shape
    SIZE blurSize{0,0}; // the backdrop's size when the blur last began
    void applyAlpha() {SetLayeredWindowAttributes(content,blurred?shell.charcoal:0,static_cast<BYTE>(std::lround(alpha*opacity()*255)),blurred?LWA_ALPHA|LWA_COLORKEY:LWA_ALPHA);}
    int px(double value) const {return static_cast<int>(std::lround(value*dpi/96));}
    int shoulder() const {return capsule?0:view==View::Closed&&targetHeight<60?11:14;}
    int radius() const {return view==View::Closed?19:ui::compact::bottomRadius;}
    HWND item(int id) const {return GetDlgItem(content,id);}
    void destroyFonts() {
        for(HFONT f:{normal,smallFont,smallStrong,strong})if(f)DeleteObject(f);
        normal=smallFont=smallStrong=strong=nullptr;
    }
    void fonts() {
        destroyFonts();
        auto make=[&](int size,int weight) {
            return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                CLIP_DEFAULT_PRECIS,static_cast<DWORD>(ui::textQuality(shell.glass)),DEFAULT_PITCH,L"Segoe UI");
        };
        normal=make(15,FW_NORMAL);smallFont=make(13,FW_NORMAL);smallStrong=make(13,FW_SEMIBOLD);
        strong=make(15,FW_SEMIBOLD);
        for(HWND control:{entry,finder})SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(normal),TRUE);
    }
    void brushes() {
        if(shellBrush)DeleteObject(shellBrush);
        if(entryBrush)DeleteObject(entryBrush);
        shellBrush=CreateSolidBrush(shell.charcoal);entryBrush=CreateSolidBrush(shell.slate);
    }
    HWND button(int id,const wchar_t* text) {
        HWND control=CreateWindowExW(0,L"BUTTON",text,WS_CHILD|WS_TABSTOP|BS_OWNERDRAW,0,0,0,0,content,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),nullptr,nullptr);
        SetWindowSubclass(control,buttonProcedure,1,reinterpret_cast<DWORD_PTR>(this));
        return control;
    }
    void controls() {
        parts.attach(content,shell.p,dpi);
        button(Main,L"Open tasks");button(MiniAdd,L"Add a task");
        parts.headerButton(Back,ui::Icon::Back,L"Back");
        for(int i=0;i<notchCategories;++i)parts.category(CategoryTab+i,categoryNames[i].first,categoryNames[i].second,!i,!i);
        for(int i=0;i<maxTabs;++i)parts.tab(ToolTab+i,L"",false,!i);
        for(int i=0;i<listCountTotal;++i)parts.tab(ListTab+i,listNames[i].name,!i,!i);
        parts.headerButton(Undo,ui::Icon::Undo,L"Undo");
        for(int i=0;i<maxToolButtons;++i)parts.headerButton(ToolButton+i,ui::Icon::Focus,L"");
        finder=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_TABSTOP|ES_AUTOHSCROLL,0,0,0,0,content,reinterpret_cast<HMENU>(Find),nullptr,nullptr);
        SendMessageW(finder,EM_LIMITTEXT,100,0);
        SetWindowSubclass(finder,entryProcedure,1,reinterpret_cast<DWORD_PTR>(this));
        for(int i=0;i<maxTiles;++i)parts.tile(Tile+i,ui::Icon::Task,L"");
        for(int i=0;i<resultColumns*resultRows;++i)parts.row(Result+i,ui::Icon::Task,L"");
        for(int i=0;i<resultColumns;++i)parts.action(MoreResults+i,L"",ui::Parts::Look::Quiet);
        parts.headerButton(ShowTasks,ui::Icon::List,L"Tasks");parts.headerButton(OpenSearch,ui::Icon::Search,L"Search");
        parts.headerButton(AllFeatures,ui::Icon::Grid,L"All tools and settings");
        parts.headerButton(Pin,ui::Icon::Pin,L"Keep open");parts.headerButton(Close,ui::Icon::Collapse,L"Collapse");parts.headerButton(Quit,ui::Icon::Exit,L"Exit Perch");
        entry=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_TABSTOP|ES_AUTOHSCROLL,0,0,0,0,content,reinterpret_cast<HMENU>(Entry),nullptr,nullptr);
        SendMessageW(entry,EM_LIMITTEXT,480,0);
        SetWindowSubclass(entry,entryProcedure,1,reinterpret_cast<DWORD_PTR>(this));
        button(EntryAdd,L"Add task");
        for(int i=0;i<maxShortcuts;++i)button(Activity+i,L"");
        button(MediaInfo,L"");button(MediaPrevious,L"Previous track");button(MediaToggle,L"Pause");button(MediaNext,L"Next track");
        for(int i=0;i<maxRows;++i){button(Check+i,L"");button(Title+i,L"");button(Star+i,L"");}
        parts.track(ListTrack,L"Tasks");
        button(When,L"");button(Important,L"Remove importance");button(Remind,L"Remind me");
        button(AssistA,L"");button(AssistB,L"");button(AssistC,L"");
        using Look=ui::Parts::Look;
        parts.action(Keep,L"Keep original text",Look::Quiet);parts.action(Details,L"Details",Look::Quiet);parts.action(Add,L"Add task",Look::Primary);
        parts.action(Existing,L"Open it",Look::Secondary);parts.action(Anyway,L"Add anyway",Look::Primary);
        tooltip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_NOPREFIX|TTS_ALWAYSTIP,0,0,0,0,content,nullptr,nullptr,nullptr);
        SendMessageW(tooltip,TTM_SETMAXTIPWIDTH,0,360);
        for(int i=0;i<maxRows;++i) {
            TOOLINFOW tool{};tool.cbSize=sizeof(tool);tool.uFlags=TTF_IDISHWND|TTF_SUBCLASS;tool.hwnd=content;
            tool.uId=reinterpret_cast<UINT_PTR>(item(Title+i));tool.lpszText=const_cast<wchar_t*>(L"");
            SendMessageW(tooltip,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&tool));
        }
        // Buttons that show only a symbol say their name on hover.
        const std::pair<int,const wchar_t*> symbols[]={{AllFeatures,L"All tools and settings"},{OpenSearch,L"Search (Ctrl+K)"},{Close,L"Collapse"},{Quit,L"Exit Perch"},{Undo,L"Undo the last change (Ctrl+Z)"},{ShowTasks,L"Tasks"},
            {Main,L"Open tasks. Press Ctrl to reach what's underneath"},{MiniAdd,L"Add a task"},{Back,L"Back (Esc)"},{Pin,L"Keep open while you use other apps"},{EntryAdd,L"Add the task. With nothing typed, or with Ctrl+Enter, set every detail first"},{Activity,L""},{Activity+1,L""},{ToolButton,L""},{ToolButton+1,L""},
            {MediaPrevious,L"Previous"},{MediaToggle,L"Play or pause"},{MediaNext,L"Next"}};
        for(auto& symbol:symbols) {
            TOOLINFOW tool{};tool.cbSize=sizeof(tool);tool.uFlags=TTF_IDISHWND|TTF_SUBCLASS;tool.hwnd=content;
            tool.uId=reinterpret_cast<UINT_PTR>(item(symbol.first));tool.lpszText=const_cast<wchar_t*>(symbol.second);
            SendMessageW(tooltip,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&tool));
        }
        for(HWND child=GetWindow(content,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))ShowWindow(child,SW_HIDE);
        fonts();brushes();
    }
    void create() {
        if(content)return;
        shell.update();
        auto instance=GetModuleHandleW(nullptr);
        WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.hInstance=instance;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
        wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
        wc.lpfnWndProc=backdropProcedure;wc.lpszClassName=backdropClass;
        if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("Could not register the notch.");
        wc.lpfnWndProc=contentProcedure;wc.lpszClassName=contentClass;
        if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("Could not register the notch.");
        backdrop=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_LAYERED|WS_EX_NOACTIVATE,backdropClass,L"",WS_POPUP,anchorX,anchorY,1,1,nullptr,nullptr,instance,this);
        if(!backdrop)throw std::runtime_error("Could not create the notch.");
        content=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_CONTROLPARENT|WS_EX_LAYERED,contentClass,L"Perch notch",WS_POPUP|WS_CLIPCHILDREN,anchorX,anchorY,1,1,backdrop,nullptr,instance,this);
        if(!content)throw std::runtime_error("Could not create the notch.");
        SetLayeredWindowAttributes(content,0,255,LWA_ALPHA);
        dpi=ui::windowDpi(content);
        controls();
        // Dropping needs OLE on this thread. Without it the notch works the same, minus the drop.
        dropTarget=new DropTarget(*this);
        for(HWND part:{backdrop,content})RegisterDragDrop(part,dropTarget);
    }
    // Files dragged from Explorer or another app. The notch keeps their paths on the shelf.
    struct DropTarget : IDropTarget {
        Impl& self;
        LONG references=1;
        bool files=false;
        explicit DropTarget(Impl& owner):self(owner){}
        virtual ~DropTarget()=default;
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override {
            if(!out)return E_POINTER;
            if(id==IID_IUnknown||id==IID_IDropTarget){*out=static_cast<IDropTarget*>(this);AddRef();return S_OK;}
            *out=nullptr;return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override {return static_cast<ULONG>(InterlockedIncrement(&references));}
        ULONG STDMETHODCALLTYPE Release() override {LONG left=InterlockedDecrement(&references);if(!left)delete this;return static_cast<ULONG>(left);}
        // Explorer leaves the file where it is when the target asks for a copy. The shelf copies nothing.
        static DWORD effect(DWORD allowed) {return allowed&DROPEFFECT_COPY?DROPEFFECT_COPY:allowed&DROPEFFECT_LINK?DROPEFFECT_LINK:DROPEFFECT_NONE;}
        static FORMATETC format() {FORMATETC f{};f.cfFormat=CF_HDROP;f.dwAspect=DVASPECT_CONTENT;f.lindex=-1;f.tymed=TYMED_HGLOBAL;return f;}
        HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* data,DWORD,POINTL,DWORD* chosen) override {
            auto wanted=format();files=data&&data->QueryGetData(&wanted)==S_OK;
            *chosen=files?effect(*chosen):DROPEFFECT_NONE;
            if(files)self.hover(true);
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE DragOver(DWORD,POINTL,DWORD* chosen) override {*chosen=files?effect(*chosen):DROPEFFECT_NONE;return S_OK;}
        HRESULT STDMETHODCALLTYPE DragLeave() override {if(files)self.hover(false);files=false;return S_OK;}
        HRESULT STDMETHODCALLTYPE Drop(IDataObject* data,DWORD,POINTL,DWORD* chosen) override {
            std::vector<std::wstring> paths;
            auto wanted=format();STGMEDIUM medium{};
            if(files&&data&&SUCCEEDED(data->GetData(&wanted,&medium))) {
                auto drop=static_cast<HDROP>(medium.hGlobal);
                UINT count=DragQueryFileW(drop,0xFFFFFFFF,nullptr,0);
                for(UINT i=0;i<count&&i<200;++i) {
                    UINT length=DragQueryFileW(drop,i,nullptr,0);
                    std::wstring path(length+1,L'\0');
                    if(length&&DragQueryFileW(drop,i,&path[0],length+1)){path.resize(length);paths.push_back(path);}
                }
                ReleaseStgMedium(&medium);
            }
            *chosen=paths.empty()?DROPEFFECT_NONE:effect(*chosen);
            bool had=files;files=false;
            if(had)self.hover(false);
            if(!paths.empty())self.dropped(paths);
            return S_OK;
        }
    };
    void hover(bool on) {
        try {
            if(dropHover==on)return;
            dropHover=on;
            if(view==View::Closed){loadActivity();tickClosed();}
            checkTuck();
        } catch(const std::exception& error){try {fail(error);}catch(...){}}
    }
    void dropped(const std::vector<std::wstring>& paths) {
        try {host.notchShelve(paths);}
        catch(const std::exception& error){try {fail(error);}catch(...){}}
    }
    // Position -----------------------------------------------------------------------------
    void anchor(HWND reference=nullptr) {
        MONITORINFO info{};info.cbSize=sizeof(info);
        if(reference)monitor=MonitorFromWindow(reference,MONITOR_DEFAULTTOPRIMARY);
        if(!monitor||!GetMonitorInfoW(monitor,&info)) {
            monitor=MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY);GetMonitorInfoW(monitor,&info);
        }
        APPBARDATA bar{};bar.cbSize=sizeof(bar);bar.uEdge=ABE_TOP;
        capsule=info.rcWork.top>info.rcMonitor.top||SHAppBarMessage(ABM_GETAUTOHIDEBAR,&bar)!=0;
        anchorX=(info.rcWork.left+info.rcWork.right)/2;
        anchorY=info.rcWork.top+(capsule?px(6):0);
    }
    int availableHeight() const {
        MONITORINFO info{};info.cbSize=sizeof(info);
        if(!GetMonitorInfoW(monitor,&info))return 1000;
        return MulDiv(info.rcWork.bottom-anchorY,96,dpi)-8;
    }
    bool shown() const {return on||temporary;}
    void apply() {
        if(!content)return;
        wasTucked=tucked();
        if(!shown()){stopSlide();slidAway=false;hideParts();return;}
        if(wasTucked) {
            if(sliding&&slide.to==0)return; // already on its way
            if(IsWindowVisible(backdrop)&&ui::motionEnabled()){startSlide(false);return;}
            stopSlide();hideParts();slidAway=true;return;
        }
        if(slidAway||(sliding&&slide.to==0)) { // back from stepping aside
            bool fromOutOfSight=slidAway;slidAway=false;
            if(ui::motionEnabled()&&view==View::Closed) {
                if(fromOutOfSight){slideShown=0;slideShift=-static_cast<int>(Slide::offset(0,slideWay()));}
                startSlide(true);
            } else stopSlide();
        }
        int fullWidth=px(contentWidth),fullHeight=px(std::max<double>(height,targetHeight));
        RECT now{};GetWindowRect(content,&now);
        RECT next{anchorX-fullWidth/2,anchorY+slideShift,anchorX-fullWidth/2+fullWidth,anchorY+slideShift+fullHeight};
        // The interior clips slightly inside the smooth edge that the backdrop draws.
        int inset=px(4),w=px(width),h=px(height),left=(fullWidth-w)/2+inset,corner=std::max(2,2*(px(radius())-inset));
        RECT shape{left,capsule?inset:-corner,left+w-2*inset+1,h-inset+1};
        bool growing=shape.bottom>=appliedRegion.bottom;
        // Keep the interior inside the shape at every moment: grow the shape first, shrink it last.
        if(growing)drawBackdrop();
        if(!EqualRect(&now,&next)||!IsWindowVisible(content))SetWindowPos(content,HWND_TOPMOST,next.left,next.top,fullWidth,fullHeight,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        if(!EqualRect(&shape,&appliedRegion)||!EqualRect(&now,&next)) {
            HRGN region=CreateRoundRectRgn(shape.left,shape.top,shape.right,shape.bottom,corner,corner);
            if(SetWindowRgn(content,region,TRUE))appliedRegion=shape;else DeleteObject(region);
        }
        if(!growing)drawBackdrop();
    }
    void hideParts() {stopWatching();ShowWindow(content,SW_HIDE);ShowWindow(backdrop,SW_HIDE);appliedRegion={};}
    // The closed notch slides all the way above the top edge of the screen.
    int slideWay() const {return std::max(1,anchorY+px(height)+px(2));}
    void startSlide(bool in) {
        slide=Slide{slideShown,in?1.0:0.0};slideStart=ui::motionTime();sliding=true;
        ui::Motion::shared().run(&slide,[this]{return slideStep();});
    }
    bool slideStep() {
        double elapsed=ui::motionTime()-slideStart;
        slideShown=slide.shown(elapsed);slideShift=-static_cast<int>(Slide::offset(slideShown,slideWay()));
        for(HWND part:{backdrop,content}){RECT r{};GetWindowRect(part,&r);SetWindowPos(part,nullptr,r.left,anchorY+slideShift,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);}
        if(!slide.done(elapsed))return true;
        sliding=false;
        if(slide.to==0){slideShown=1;slideShift=0;hideParts();slidAway=true;}
        return false;
    }
    void stopSlide() {ui::Motion::shared().stop(&slide);sliding=false;slideShown=1;slideShift=0;}
    void drawBackdrop() {
        if(tucked())return;
        if(shell.glass!=blurred){blurred=ui::blurBehind(backdrop,shell.glass)&&shell.glass;applyAlpha();}
        float s=static_cast<float>(px(shoulder()));
        int w=px(width)+2*static_cast<int>(s),h=px(height);
        if(!ensureSurface(w,h))return;
        HRGN cut=nullptr; // the notch's shape, while Windows blurs behind it
        {
            using namespace Gdiplus;
            GdiFlush();
            for(int y=0;y<h;++y)std::memset(static_cast<BYTE*>(surfaceBits)+static_cast<std::size_t>(y)*surfaceWidth*4,0,static_cast<std::size_t>(w)*4);
            Bitmap picture(w,h,surfaceWidth*4,PixelFormat32bppPARGB,static_cast<BYTE*>(surfaceBits));
            Graphics graphics(&picture);graphics.SetSmoothingMode(SmoothingModeAntiAlias);graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
            float r=static_cast<float>(px(radius()));
            GraphicsPath path;outline(path,static_cast<float>(w),static_cast<float>(h),s,r,capsule);
            SolidBrush fill(blurred?Color(glassShade,0,0,0):ui::color(shell.charcoal));graphics.FillPath(&fill,&path);
            if(blurred) { // a sheen over the upper part, and light along the rim, brighter at the top
                LinearGradientBrush sheen(PointF(0,-1),PointF(0,h*.45f+1),Color(shell.light?70:28,255,255,255),Color(0,255,255,255));
                graphics.SetClip(&path);graphics.FillRectangle(&sheen,0.f,0.f,static_cast<REAL>(w),h*.45f);graphics.ResetClip();
                LinearGradientBrush light(PointF(0,-1),PointF(0,static_cast<REAL>(h+1)),Color(shell.light?170:110,255,255,255),Color(shell.light?50:18,255,255,255));
                Pen rim(&light,static_cast<float>(std::max(1,px(1))));rim.SetAlignment(PenAlignmentInset);graphics.DrawPath(&rim,&path);
            }
            if(shell.highContrast||shell.light){Pen edge(ui::color(shell.border),static_cast<float>(px(shell.light?1:2)));edge.SetAlignment(PenAlignmentInset);graphics.DrawPath(&edge,&path);}
            double progress=currentProgress();
            if(progress>=0&&!animating()) {
                float thickness=static_cast<float>(dpi)/96*2;
                auto points=track(static_cast<float>(w),static_cast<float>(h),s,r,thickness*1.25f,capsule);
                COLORREF lit=compact.activity==NotchActivity::Break||(compact.activity==NotchActivity::Extra&&compact.tint==ExtraTint::Warning)?shell.amber:
                    compact.activity==NotchActivity::Extra&&compact.tint==ExtraTint::Danger?shell.salmon:shell.seafoam;
                Pen bright(ui::color(lit),thickness);bright.SetStartCap(LineCapRound);bright.SetEndCap(LineCapRound);bright.SetLineJoin(LineJoinRound);
                auto done=portion(points,progress);
                if(done.size()>1)graphics.DrawLines(&bright,done.data(),static_cast<INT>(done.size()));
            }
            if(blurred){Region shape(&path);cut=shape.GetHRGN(&graphics);}
        }
        POINT at{anchorX-w/2,anchorY+slideShift},origin{0,0};SIZE size{w,h};BLENDFUNCTION blend{AC_SRC_OVER,0,static_cast<BYTE>(std::lround(opacity()*255)),AC_SRC_ALPHA};
        UpdateLayeredWindow(backdrop,nullptr,&at,&size,surface,&origin,0,&blend,ULW_ALPHA);
        // Windows blurs everything inside the window's region, so while it blurs the region is the notch's shape.
        // The blur keeps the size the window had when it began, so it begins again whenever the notch changes size.
        if(cut){
            if(blurSize.cx!=w||blurSize.cy!=h){ui::blurBehind(backdrop,false);ui::blurBehind(backdrop,true);blurSize=size;}
            if(SetWindowRgn(backdrop,cut,FALSE))shaped=true;else DeleteObject(cut);
        } else if(shaped){SetWindowRgn(backdrop,nullptr,FALSE);shaped=false;blurSize=SIZE{0,0};}
        if(!IsWindowVisible(backdrop))ShowWindow(backdrop,SW_SHOWNOACTIVATE);
    }
    double currentProgress() const {
        auto activity=compact.activity;
        return view==View::Closed&&(activity==NotchActivity::Extra||activity==NotchActivity::Focus||activity==NotchActivity::Break)?compact.progress:-1;
    }
    bool animating() const {return animationLength>0;}
    void resize(int newWidth,int newHeight,bool animate) {
        if(view!=View::Closed)stopWatching();
        targetWidth=newWidth;targetHeight=newHeight;
        bool opening=newHeight>=height;
        // Keep the larger layout in place while the silhouette grows or shrinks around it.
        contentWidth=std::max(newWidth,static_cast<int>(std::ceil(width)));
        if(view!=View::Closed)contentWidth=newWidth;
        if(!animate||!ui::motionEnabled()||!shown()||(std::abs(newWidth-width)<1&&std::abs(newHeight-height)<1)) {
            finish();return;
        }
        fromWidth=width;fromHeight=height;animationStart=ui::motionTime()-16;animationLength=opening?240:170;
        leaving=view==View::Closed&&height>60;
        if(view!=View::Closed&&height<60)setAlpha(0);
        if(step())ui::Motion::shared().run(this,[this]{return step();});
    }
    void finish() {
        ui::Motion::shared().stop(this);animationLength=0;
        width=targetWidth;height=targetHeight;
        if(view==View::Closed)contentWidth=targetWidth;
        arrange();apply();
        if(leaving&&shown()&&ui::motionEnabled()) {
            // The compact line fades in once the shape has settled.
            leaving=false;UpdateWindow(content);double start=ui::motionTime();
            ui::Motion::shared().run(this,[this,start]{setAlpha((ui::motionTime()-start)/90);return alpha<1;});
            return;
        }
        leaving=false;setAlpha(1);
    }
    bool step() {
        double t=(ui::motionTime()-animationStart)/animationLength;
        if(t>=1){finish();return false;} // a fade started by finish() runs on its own
        double eased=ui::easeOut(t);
        width=fromWidth+(targetWidth-fromWidth)*eased;height=fromHeight+(targetHeight-fromHeight)*eased;
        apply();
        if(leaving)setAlpha(1-t*2.2);else if(alpha<1)setAlpha((t-.12)*2);
        UpdateWindow(content);
        return true;
    }
    // Content ------------------------------------------------------------------------------
    int textWidth(const std::wstring& text,HFONT font) const {
        HDC dc=GetDC(content);auto old=SelectObject(dc,font);SIZE size{};
        GetTextExtentPoint32W(dc,text.c_str(),static_cast<int>(text.size()),&size);
        SelectObject(dc,old);ReleaseDC(content,dc);
        return MulDiv(size.cx,96,dpi)+1;
    }
    std::wstring steadyDigits(std::wstring text) const {
        for(auto& c:text)if(c>=L'0'&&c<=L'9')c=L'0';
        return text;
    }
    void place(int id,int x,int y,int w,int h) {
        HWND control=item(id);RECT now{};GetWindowRect(control,&now);MapWindowPoints(nullptr,content,reinterpret_cast<POINT*>(&now),2);
        RECT next{px(x),px(y),px(x+w),px(y+h)}; // both edges rounded the same way, so neighbors never overlap
        if(EqualRect(&now,&next)&&(GetWindowLongPtrW(control,GWL_STYLE)&WS_VISIBLE))return;
        SetWindowPos(control,nullptr,next.left,next.top,next.right-next.left,next.bottom-next.top,SWP_NOZORDER|SWP_NOACTIVATE|SWP_SHOWWINDOW);
    }
    void setText(int id,const std::wstring& text) {
        HWND control=item(id);
        if(windowText(control)!=text)SetWindowTextW(control,text.c_str());
    }
    std::wstring entryText() const {return windowText(entry);}
    // The titles of other apps' media can be long. Short ones keep their natural width.
    std::wstring shortened(const std::wstring& title,HFONT font,int width) const {
        if(textWidth(title,font)<=width)return title;
        HDC dc=GetDC(content);auto old=SelectObject(dc,font);SIZE size{};int count=0;
        GetTextExtentExPointW(dc,title.c_str(),static_cast<int>(title.size()),px(std::max(0,width-textWidth(L"\u2026",font))),&count,nullptr,&size);
        SelectObject(dc,old);ReleaseDC(content,dc);
        while(count>0&&(IS_LOW_SURROGATE(title[count])||title[count-1]==L' '))--count;
        return count?title.substr(0,count)+L"\u2026":L"";
    }
    NotchView fitted(NotchView value,HFONT labelFont,HFONT valueFont,int width) const {
        if(!isMedia(value.activity))return value;
        auto room=[&]{return width-30-(value.value.empty()?0:textWidth(steadyDigits(value.value),valueFont)+8);};
        // Where space is short, the time played matters more than the length.
        if(room()<50)value.value=value.value.substr(0,value.value.find(L" /"));
        value.label=room()<30?L"":shortened(value.label,labelFont,std::min(mediaTitleWidth,room()));
        return value;
    }
    // While something plays, the closed notch carries its buttons, so no click is needed to open it first.
    bool compactControls() const {return media&&isMedia(compact.activity);}
    static constexpr int mediaButton=34;
    int controlsWidth() const {return compactControls()?3*mediaButton+4:0;}
    int birdWidth() const {return bird&&compact.activity!=NotchActivity::Idle?30:0;} // when nothing else shows, the bird takes the place of Perch's mark
    NotchView compactFitted() const {return fitted(compact,normal,strong,closedLimit-controlsWidth()-birdWidth());}
    int compactWidth() const {
        auto compact=compactFitted();
        int value=compact.value.empty()?0:textWidth(steadyDigits(compact.value),strong)+8,label=textWidth(compact.label,normal);
        if(lyrics&&isMedia(compact.activity)&&!compact.label.empty())label=std::max(label,std::min(mediaTitleWidth,closedLimit-controlsWidth()-30-value)); // lyric lines come and go; the width stays
        int text=label+value;
        return std::max(compact.activity==NotchActivity::Idle?160:200,16+20+10+text+14+50)+controlsWidth()+birdWidth();
    }
    int compactHeight() const {return compact.activity==NotchActivity::Idle?42:44;}
    struct Chips { std::vector<std::pair<int,RECT>> items; };
    std::wstring chipText(int id) const {
        switch(id) {
        case When: {
            if(due)return friendlyTaskTime(due,currentTime());
            std::wstring text;
            if(suggestion.hasDate) {
                SYSTEMTIME noon{};noon.wYear=static_cast<WORD>(suggestion.date.year);noon.wMonth=static_cast<WORD>(suggestion.date.month);
                noon.wDay=static_cast<WORD>(suggestion.date.day);noon.wHour=12;
                text=friendlyTaskTime(taskTimeFromLocal(noon),currentTime());text=text.substr(0,text.find(L','));
            }
            if(suggestion.hasTime){std::wostringstream s;s<<std::setfill(L'0')<<std::setw(2)<<suggestion.hour<<L':'<<std::setw(2)<<suggestion.minute;text+=(text.empty()?L"":L", ")+s.str();}
            return text.empty()?L"Date or time":text;
        }
        case Important:return L"Important";
        case Remind:return remind?L"Reminder on":L"Remind me";
        case AssistA:return suggestion.hasDate?L"9:00":L"Today";
        case AssistB:return suggestion.hasDate?L"14:00":L"Tomorrow";
        case AssistC:return L"18:00";
        }
        return {};
    }
    Chips chips() const {
        Chips result;
        if(literal)return result;
        std::vector<int> ids;
        if(suggestion.hasDate||suggestion.hasTime||suggestion.invalid)ids.push_back(When);
        if(suggestion.important)ids.push_back(Important);
        if(due>currentTime())ids.push_back(Remind);
        if(!suggestion.conflict&&!suggestion.invalid&&suggestion.hasDate!=suggestion.hasTime) {
            ids.push_back(AssistA);ids.push_back(AssistB);if(suggestion.hasDate)ids.push_back(AssistC);
        }
        // One row. On a narrow screen the suggestions give way first.
        int x=taskX,limit=frame().inner();
        for(int id:ids) {
            bool removable=id==When||id==Important;
            int w=textWidth(chipText(id),smallFont)+22+(removable?20:0)+(id==Important?20:0);
            if(x+w>limit)break;
            result.items.push_back({id,{x,0,x+w,chipHeight}});x+=w+6;
        }
        return result;
    }
    std::wstring warning() const {
        // While typing, one line is reserved for the final minute before a power action.
        for(const auto& a:activities)if(a.activity==NotchActivity::Power&&powerUrgent)return a.label+L" in "+a.value+L". Cancel it from Power schedule.";
        return {};
    }
    bool powerUrgent=false;
    std::wstring line() const {
        if(!message.empty())return message;
        auto power=warning();if(!power.empty())return power;
        return view==View::Capture?problem:L"";
    }
    // The compact notch: a header row and a content row, always the same size.
    bool homeView() const {return view==View::Tasks||view==View::Capture;}
    bool isOpen() const {return view!=View::Closed;}
    ui::compact::Frame frame() const {
        MONITORINFO info{};info.cbSize=sizeof(info);
        if(!GetMonitorInfoW(monitor,&info))return ui::compact::frame(1920,1080);
        return ui::compact::frame(MulDiv(info.rcWork.right-info.rcWork.left,96,dpi),MulDiv(info.rcMonitor.bottom-info.rcMonitor.top,96,dpi));
    }
    // Its messages take the place of the tabs for a moment, so nothing moves.
    bool noting() const {return isOpen()&&!message.empty();}
    int visibleRows() const {return std::min(maxRows,static_cast<int>(rows.size()));}
    int viewHeight() const {
        switch(view) {
        case View::Tasks:case View::Capture:case View::Categories:case View::Search:case View::Tool:return frame().height;
        default:return compactHeight();
        }
    }
    int viewWidth() const {return isOpen()?frame().width:compactWidth();}
    bool pinned() const {return view==View::Tool&&GetPropW(tool,L"Perch.Pinned")!=nullptr;}
    void pin(HWND target,bool keep) {
        if(keep)SetPropW(target,L"Perch.Pinned",reinterpret_cast<HANDLE>(1));else RemovePropW(target,L"Perch.Pinned");
    }
    // Tools are the children without an id.
    static bool isTool(HWND child) {return !GetDlgCtrlID(child);}
    template<class Action> void eachTool(Action act) {
        for(HWND child=GetWindow(content,GW_CHILD);child;) {HWND next=GetWindow(child,GW_HWNDNEXT);if(isTool(child))act(child);child=next;}
    }
    static bool blank(const std::wstring& value) {return value.find_first_not_of(L" \t")==std::wstring::npos;}
    std::wstring describe(const Task& task) const {
        std::wstring text=task.title;
        if(task.starred)text+=L", important";
        if(task.dueAt) {
            text+=L", due "+formattedTaskTime(task.dueAt);
            text+=task.reminderMinutes<0?L", no reminder":task.reminderMinutes?L", reminder "+number(task.reminderMinutes)+L" minutes before":L", reminder at task time";
            if(task.repeat)text+=std::wstring(L", ")+repeatName(task.repeat);
        }
        return text;
    }
    static bool isTab(int id) {return (id>=ListTab&&id<ListTab+listCountTotal)||(id>=CategoryTab&&id<CategoryTab+notchCategories)||(id>=ToolTab&&id<ToolTab+maxTabs);}
    void hideAll(const std::vector<int>& keep) {
        for(HWND child=GetWindow(content,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
            int id=GetDlgCtrlID(child);
            if(!id) {
                if((view!=View::Tool||child!=tool)&&(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)) {
                    if(IsChild(child,GetFocus()))SetFocus(content);
                    ShowWindow(child,SW_HIDE);
                }
                continue;
            }
            // The control's own flag: IsWindowVisible is false for every control while the notch itself is hidden,
            // and a control left showing then reappears over the new layout when the notch comes back.
            if(std::find(keep.begin(),keep.end(),id)==keep.end()&&(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)) {
                if(GetFocus()==child) {
                    if(noting()&&isTab(id))hiddenFocus=id;
                    SetFocus(content);
                }
                ShowWindow(child,SW_HIDE);
            }
        }
    }
    std::wstring toolTitle() const {return headerIsOwn||toolTabs.empty()?windowText(tool):categoryNames[static_cast<int>(category)].second;}
    void arrange() {
        std::vector<int> keep;
        if(message.empty())titled(L"Perch notch");
        auto put=[&](int id,int x,int y,int w,int h){place(id,x,y,w,h);keep.push_back(id);};
        namespace c=ui::compact;
        auto shape=frame();
        int inner=shape.inner();
        // Header buttons count from the right edge; a row of tabs fills what is left.
        auto header=[&](int id,int fromRight){put(id,c::inset+c::headerButtonX(inner,fromRight),shape.headerY,c::headerButton,c::headerButton);};
        auto tabRow=[&](int base,int count,int x,int buttons,int& offset) {
            if(noting()||!count)return;
            std::vector<HWND> tabs;for(int i=0;i<count;++i)tabs.push_back(item(base+i));
            auto spans=parts.tabRow(tabs,x,c::headerButtonX(inner,buttons-1)-c::gap-x,offset);
            for(int i=0;i<count;++i)put(base+i,c::inset+spans[i].x,shape.headerY+c::tabTop,spans[i].width,c::tabHeight);
        };
        switch(view) {
        case View::Closed: {
            int right=contentWidth-54-controlsWidth();
            put(Main,4,0,right,targetHeight-4);put(MiniAdd,contentWidth-48,0,44,targetHeight-4);
            if(compactControls()) {
                int x=4+right+2;
                put(MediaPrevious,x,0,mediaButton,targetHeight-4);put(MediaToggle,x+mediaButton,0,mediaButton,targetHeight-4);put(MediaNext,x+2*mediaButton,0,mediaButton,targetHeight-4);
                setText(MediaToggle,mediaPlaying?L"Pause":L"Play");
                EnableWindow(item(MediaPrevious),canPrevious);EnableWindow(item(MediaNext),canNext);
            }
            std::wstring name=compact.label;
            if(compact.activity==NotchActivity::Power)name+=L" scheduled";
            setText(Main,name+L", open");
            break;}
        case View::Tasks:case View::Capture: {
            header(Quit,0);header(Close,1);setText(Close,L"Collapse");header(AllFeatures,2);header(OpenSearch,3);header(Undo,4);
            if(GetFocus()==item(Undo)&&!host.notchCanUndo())SetFocus(entry);
            EnableWindow(item(Undo),host.notchCanUndo());
            parts.title(item(ListTab),counts.active?L"All "+number(counts.active):L"All");
            tabRow(ListTab,listCountTotal,c::categoryStart,5,listOffset);
            int left=c::inset,y=shape.contentY,second=y+c::rowStep;
            put(EntryAdd,left+entryWidth-36,y+8,28,28);
            SetWindowPos(entry,nullptr,px(left+14),px(y+11),px(entryWidth-14-44),px(22),SWP_NOZORDER|SWP_NOACTIVATE|SWP_SHOWWINDOW);keep.push_back(Entry);
            if(!saveProblem.empty()) {} // a card in the same place says that the task was not saved
            else if(mediaShown()) {
                int button=36,buttons=left+entryWidth-3*button-4;
                put(MediaInfo,left,second,buttons-left,c::rowHeight);setText(MediaInfo,(mediaPlaying?L"Playing: ":L"Paused: ")+mediaView.label);
                put(MediaPrevious,buttons,second+4,button,button);put(MediaToggle,buttons+button,second+4,button,button);put(MediaNext,buttons+2*button,second+4,button,button);
                setText(MediaToggle,mediaPlaying?L"Pause":L"Play");
                EnableWindow(item(MediaPrevious),canPrevious);EnableWindow(item(MediaNext),canNext);
            } else for(int i=0;i<static_cast<int>(shortcuts.size());++i) {
                auto span=c::column(entryWidth,maxShortcuts,i);const auto& shortcut=shortcuts[i];
                put(Activity+i,left+span.x,second,span.width,c::rowHeight);
                auto name=(shortcut.idle?shortcut.view.activity==NotchActivity::Focus?L"Start ":L"Open ":L"Open ")+shortcut.view.label;
                setText(Activity+i,name);setTip(Activity+i,name);
            }
            int tasks=left+taskX,width=inner-taskX;
            if(view==View::Capture) {
                for(auto& chip:chips().items) {
                    if(duplicate)break;
                    put(chip.first,left+chip.second.left,y+34,chip.second.right-chip.second.left,chipHeight);
                    setText(chip.first,chip.first==When?L"Remove date and time: "+chipText(When):chip.first==Important?L"Remove importance":chipText(chip.first));
                }
                int main=duplicate?Anyway:Add,other=duplicate?Existing:0,at=left+inner,row=y+c::contentHeight-c::tabHeight;
                auto action=[&](int id,bool fromRight,int& edge) {
                    int w=std::max(72,parts.measure(windowText(item(id)),true)+32);
                    if(fromRight)edge-=w;
                    put(id,edge,row,w,c::tabHeight);
                    edge+=fromRight?-c::gap:w+c::gap;
                };
                action(main,true,at);if(other)action(other,true,at);
                if(!duplicate){int from=tasks+2-(shell.p.highContrast?0:16); // without a frame their text starts under the title
                    if(!literal)action(Keep,false,from);action(Details,false,from);}
            } else {
                int count=visibleRows(),end=tasks+width-12;
                for(int i=0;i<count;++i) {
                    const Task& task=rows[i];int top=y+i*taskHeight;
                    put(Check+i,tasks,top,32,taskHeight);put(Title+i,tasks+32,top,end-36-tasks-32,taskHeight);put(Star+i,end-36,top,36,taskHeight);
                    setText(Check+i,(task.completed?L"Reopen ":L"Complete ")+describe(task));
                    setText(Title+i,describe(task));
                    setText(Star+i,(task.starred?L"Remove importance: ":L"Mark important: ")+task.title);
                    setTip(Title+i,textWidth(task.title,normal)>titleRoom(task,end-36-tasks-32)?task.title:L"");
                }
                if(total>maxRows) {
                    put(ListTrack,left+inner-8,y+2,8,c::trackHeight);
                    parts.scroll(item(ListTrack),total,maxRows,first);
                }
            }
            break;}
        case View::Categories: {
            header(Quit,0);header(Close,1);header(OpenSearch,2);header(ShowTasks,3);setText(Close,L"Collapse");
            tabRow(CategoryTab,notchCategories,c::categoryStart,4,categoryOffset);
            auto shown=tiles();int count=static_cast<int>(shown.size());
            for(int i=0;i<count;++i) {
                auto span=c::column(inner,count,i);
                put(Tile+i,c::inset+span.x,shape.contentY,span.width,c::contentHeight);
            }
            describeTiles();
            break;}
        case View::Search: {
            header(Quit,0);header(Close,1);setText(Close,L"Collapse");put(Back,c::inset,shape.headerY,c::headerButton,c::headerButton);
            int x=c::inset+c::toolTitle+40,room=searchRight()-14-x,hint=searchNote().empty()?0:noting()?std::min(room*2/3,textWidth(message,smallFont)+4):textWidth(searchNote(),smallFont);
            SetWindowPos(finder,nullptr,px(x),px(shape.headerY+7),px(std::max(80,room-(hint?hint+12:0))),px(22),SWP_NOZORDER|SWP_NOACTIVATE|SWP_SHOWWINDOW);keep.push_back(Find);
            if(finding)for(int column=0;column<resultColumns;++column) {
                auto span=c::column(inner,resultColumns,column);
                for(int row=0;row<shownResults(column);++row) {
                    int id=Result+column*resultRows+row;
                    put(id,c::inset+span.x,shape.contentY+resultTop+row*resultStep,span.width,resultHeight);
                    describeResult(id,column,row);
                }
                if(foundCount[column]>resultRows) {
                    HWND more=item(MoreResults+column);
                    auto range=number(foundFirst[column]+1)+L"\u2013"+number(foundFirst[column]+shownResults(column))+L" of "+number(foundCount[column]);
                    parts.title(more,range);int w=parts.measure(range)+16;
                    put(MoreResults+column,c::inset+span.right()-w,shape.contentY-1,w,20);
                }
            }
            break;}
        case View::Tool: {
            put(Back,c::inset,shape.headerY,c::headerButton,c::headerButton);header(Pin,2);header(Close,1);header(Quit,0);setText(Close,L"Collapse");
            if(headerIsOwn)for(int i=0;i<static_cast<int>(ownHeader.buttons.size())&&i<maxToolButtons;++i)header(ToolButton+i,3+i);
            parts.title(item(Pin),pinned()?L"Keep open: on":L"Keep open: off");parts.state(item(Pin),L"",pinned());
            tabRow(ToolTab,toolTabCount(),c::toolTitle+textWidth(toolTitle(),strong)+c::tabPadding+11,toolButtons(),toolTabOffset);
            SetWindowPos(tool,nullptr,px(c::inset),px(shape.contentY),px(c::inset+inner)-px(c::inset),
                px(c::contentHeight),SWP_NOZORDER|SWP_NOACTIVATE);
            if(!(GetWindowLongPtrW(tool,GWL_STYLE)&WS_VISIBLE))ShowWindow(tool,SW_SHOWNA);
            break;}
        }
        hideAll(keep);
        if(hiddenFocus&&!noting()) {
            if(GetFocus()==content&&IsWindowVisible(item(hiddenFocus)))SetFocus(item(hiddenFocus));
            hiddenFocus=0;
        }
        if(homeView())ShowWindow(entry,SW_SHOWNA);
        InvalidateRect(content,nullptr,FALSE);
        for(HWND child=GetWindow(content,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))InvalidateRect(child,nullptr,FALSE);
    }
    void setTip(int id,const std::wstring& text) {
        auto& kept=tooltipText[id];if(kept==text)return;
        kept=text;TOOLINFOW tool{};tool.cbSize=sizeof(tool);tool.hwnd=content;tool.uId=reinterpret_cast<UINT_PTR>(item(id));
        tool.lpszText=const_cast<wchar_t*>(kept.c_str());SendMessageW(tooltip,TTM_UPDATETIPTEXTW,0,reinterpret_cast<LPARAM>(&tool));
    }
    // The due time stands at the right end of its task, after a sign when the task repeats.
    std::wstring dueText(const Task& task) const {
        if(!task.dueAt)return L"";
        auto now=currentTime();return (task.dueAt<now&&!task.completed?L"Overdue, ":L"")+friendlyTaskTime(task.dueAt,now);
    }
    int titleRoom(const Task& task,int width) const {
        auto due=dueText(task);return width-6-(due.empty()?4:textWidth(due,smallFont)+4+14+(task.repeat?18:0));
    }
    // Music takes the shortcuts' place, unless the computer is about to turn off.
    bool mediaShown() const {return media&&!powerUrgent;}
    void load() {
        counts=host.notchCounts();total=listCount(counts,filter);
        first=std::max(0,std::min(first,total-maxRows));
        rows=host.notchTasks(filter,L"",first,maxRows);
    }
    const ListName& listName() const {
        for(auto& name:listNames)if(name.filter==filter)return name;
        return listNames[0];
    }
    void chooseList(Filter next) {
        filter=next;first=0;
        for(int i=0;i<listCountTotal;++i)if(listNames[i].filter==next)parts.choose(item(ListTab+i));
    }
    std::vector<NotchFeature> tiles() const {
        auto result=categoryFeatures(features,category);
        if(result.size()>maxTiles)result.resize(maxTiles);
        return result;
    }
    // What the tiles say changes while they are shown, such as the time a timer has left.
    void describeTiles() {
        auto shown=tiles();
        for(int i=0;i<static_cast<int>(shown.size());++i) {
            HWND tile=item(Tile+i);
            parts.picture(tile,static_cast<ui::Icon>(shown[i].icon));parts.title(tile,shown[i].label);parts.state(tile,shown[i].state,shown[i].active);
        }
    }
    int searchRight() const {return ui::compact::inset+ui::compact::headerButtonX(frame().inner(),1)-ui::compact::gap;} // left of collapse and exit
    std::wstring searchNote() const {return noting()?message:finding&&bestResult?L"Enter opens the first result":L"";}
    int shownResults(int column) const {return std::max(0,std::min(resultRows,foundCount[column]-foundFirst[column]));}
    void describeResult(int id,int column,int row) {
        HWND control=item(id);bool best=id==bestResult; // Enter opens this one
        if(column==2) {
            auto& task=foundTasks[row];
            parts.picture(control,ui::Icon::Task);parts.title(control,task.title);
            parts.state(control,task.completed?L"Done":task.dueAt?friendlyTaskTime(task.dueAt,currentTime()):L"",best);
        } else {
            auto& feature=foundFeatures[column][foundFirst[column]+row];
            parts.picture(control,static_cast<ui::Icon>(feature.icon));parts.title(control,feature.name);parts.state(control,feature.state,best);
        }
    }
    void find(bool fromStart=true) {
        auto text=windowText(finder);
        features=host.notchFeatures();finding=text.find_first_not_of(L" \t")!=std::wstring::npos;
        for(auto& column:foundFeatures)column.clear();
        foundTasks.clear();bestResult=0;
        if(fromStart)for(int& first:foundFirst)first=0;
        if(!finding){for(int& count:foundCount)count=0;return;}
        for(auto& feature:matchFeatures(features,text,features.size())) {
            int column=feature.category==NotchCategory::Settings?1:0;
            if(!bestResult)bestResult=Result+column*resultRows; // the list has the best match first
            foundFeatures[column].push_back(feature);
        }
        for(int i=0;i<2;++i)foundCount[i]=static_cast<int>(foundFeatures[i].size());
        foundCount[2]=host.notchMatches(text);
        for(int i=0;i<resultColumns;++i)foundFirst[i]=std::max(0,std::min(foundFirst[i],foundCount[i]-resultRows));
        if(foundCount[2])foundTasks=host.notchTasks(Filter::All,text,foundFirst[2],resultRows);
        foundCount[2]=std::min(foundCount[2],foundFirst[2]+static_cast<int>(foundTasks.size())+std::max(0,foundCount[2]-foundFirst[2]-resultRows));
        if(!bestResult&&foundCount[2])bestResult=Result+2*resultRows;
        if(bestResult&&foundFirst[(bestResult-Result)/resultRows])bestResult=0; // scrolled out of view
    }
    void scrollResults(int column,int first) {
        first=std::max(0,std::min(first,foundCount[column]-resultRows));
        if(first==foundFirst[column])return;
        foundFirst[column]=first;find(false);arrange();
    }
    // Makes the notch available. When it is turned off, it leaves again after use.
    void summon(HWND reference) {
        if(!content){anchor(reference);create();anchor(reference);}
        if(!on&&view==View::Closed){temporary=true;width=160;height=42;}
    }
    void openCategory(NotchCategory next) {
        if(!shown())return;
        category=next;features=host.notchFeatures();message.clear();messageIsError=false;
        parts.choose(item(CategoryTab+static_cast<int>(category)));
        show(View::Categories);
    }
    void openFeatures() {
        if(!shown())return;
        load();loadActivity();openCategory(category);activate(item(CategoryTab+static_cast<int>(category)));
    }
    void openSearch(bool keepText=false) {
        if(!shown())return;
        if(view!=View::Search)searchBack=view==View::Categories||(view==View::Tool&&toolBack==View::Categories)?View::Categories:View::Tasks;
        loadActivity();message.clear();messageIsError=false;
        if(!keepText){refreshing=true;SetWindowTextW(finder,L"");refreshing=false;}
        find();show(View::Search);activate(finder);
        if(keepText)SendMessageW(finder,EM_SETSEL,0,-1);
    }
    void leaveSearch() {if(searchBack==View::Categories)openFeatures();else openTasks(false);}
    // Arrow keys: down from the tabs into the tiles, and through the columns of a search.
    bool arrow(WPARAM key,HWND focus) {
        if(key!=VK_DOWN&&key!=VK_UP&&key!=VK_LEFT&&key!=VK_RIGHT)return false;
        int id=focus?GetDlgCtrlID(focus):0,step=key==VK_RIGHT?1:key==VK_LEFT?-1:0;
        if(homeView()) { // the tasks have their own keys
            if(key==VK_DOWN&&id>=ListTab&&id<ListTab+listCountTotal){SetFocus(view==View::Tasks&&visibleRows()?item(Title):entry);return true;}
            if(key!=VK_UP||focus!=entry||noting())return false;
            for(int i=0;i<listCountTotal;++i)if(listNames[i].filter==filter)SetFocus(item(ListTab+i));
            return true;
        }
        if(view==View::Tool) {
            if(key!=VK_DOWN||id<ToolTab||id>=ToolTab+maxTabs)return false;
            SetFocus(GetNextDlgTabItem(tool,nullptr,FALSE));return true;
        }
        if(view==View::Categories) {
            if(id>=CategoryTab&&id<CategoryTab+notchCategories){if(key!=VK_DOWN)return false;SetFocus(item(Tile));return true;}
            if(id<Tile||id>=Tile+maxTiles)return false;
            if(key==VK_UP)SetFocus(item(CategoryTab+static_cast<int>(category)));
            else if(step&&id+step>=Tile&&id+step<Tile+static_cast<int>(tiles().size()))SetFocus(item(id+step));
            return true;
        }
        if(focus==finder) {
            if(key!=VK_DOWN)return false;
            int target=bestResult;
            for(int column=0;!target&&column<resultColumns;++column)if(shownResults(column))target=Result+column*resultRows;
            if(target)SetFocus(item(target));
            return true;
        }
        int index=id-Result;if(index<0||index>=resultColumns*resultRows)return false;
        int column=index/resultRows,row=index%resultRows;
        if(step) {
            int next=column+step;while(next>=0&&next<resultColumns&&!shownResults(next))next+=step;
            if(next>=0&&next<resultColumns)SetFocus(item(Result+next*resultRows+std::min(row,shownResults(next)-1)));
        } else if(key==VK_DOWN) {
            if(row+1<shownResults(column))SetFocus(item(id+1));else scrollResults(column,foundFirst[column]+1);
        } else if(row)SetFocus(item(id-1));
        else if(foundFirst[column])scrollResults(column,foundFirst[column]-1);
        else SetFocus(finder);
        return true;
    }
    void openList(Filter next) {
        if(!shown())return;
        // From the tabs the keyboard stays there; from elsewhere it goes to the tasks.
        HWND keyboard=GetFocus();int id=keyboard?GetDlgCtrlID(keyboard):0;bool alongTabs=homeView()&&id>=ListTab&&id<ListTab+listCountTotal;
        chooseList(next);load();loadActivity();message.clear();messageIsError=false;
        show(View::Tasks);activate(alongTabs?keyboard:visibleRows()?item(Check):entry);
    }
    // Tools --------------------------------------------------------------------------------
    void openTool(HWND next,HWND focusOn,int feature,bool keepOpen) {
        if(!shown())return;
        if(justCompleted)finishRow();
        if(view!=View::Tool)toolBack=view==View::Search?View::Search:view==View::Categories||(view==View::Closed&&feature)?View::Categories:View::Tasks;
        if(!GetPropW(next,L"Perch.Known")){SetPropW(next,L"Perch.Known",reinterpret_cast<HANDLE>(1));pin(next,keepOpen);}
        HWND keyboard=GetFocus();
        // Moving through the tabs with the arrow keys keeps the keyboard on the tabs.
        bool alongTabs=view==View::Tool&&keyboard&&GetDlgCtrlID(keyboard)>=ToolTab&&GetDlgCtrlID(keyboard)<ToolTab+maxTabs&&((GetKeyState(VK_LEFT)|GetKeyState(VK_RIGHT)|GetKeyState(VK_UP)|GetKeyState(VK_DOWN))&0x8000);
        resumeUntil=0;message.clear();messageIsError=false;loadActivity();
        tool=next;toolFeature=feature;toolTabs.clear();
        if(feature) {
            features=host.notchFeatures();
            for(auto& entry:features)if(entry.id==feature){category=entry.category;toolTabs=categoryFeatures(features,category,true);}
        }
        describeHeader();
        show(View::Tool);activate(alongTabs?keyboard:focusOn?focusOn:GetNextDlgTabItem(tool,nullptr,FALSE));
    }
    int toolTabCount() const {return std::min(maxTabs,static_cast<int>(headerIsOwn?ownHeader.tabs.size():toolTabs.size()));}
    int toolButtons() const {return 3+(headerIsOwn?std::min(maxToolButtons,static_cast<int>(ownHeader.buttons.size())):0);} // at the right, with pin, collapse and exit
    // The tabs of the tool in view: its category's, or its own.
    void describeHeader() {
        ownHeader={};headerIsOwn=tool&&SendMessageW(tool,ui::toolHeaderMessage,0,reinterpret_cast<LPARAM>(&ownHeader))!=0;
        std::vector<HWND> tabs;int count=toolTabCount(),chosen=headerIsOwn?ownHeader.chosen:-1;
        for(int i=0;i<maxTabs;++i) {
            tabs.push_back(item(ToolTab+i));
            parts.title(tabs[i],i>=count?L"":headerIsOwn?ownHeader.tabs[i]:toolTabs[i].label);
            if(i<count&&!headerIsOwn&&toolTabs[i].id==toolFeature)chosen=i;
        }
        if(chosen>=0&&chosen<count)parts.choose(tabs[chosen]);else parts.chooseNone(tabs);
        if(headerIsOwn)for(int i=0;i<static_cast<int>(ownHeader.buttons.size())&&i<maxToolButtons;++i) {
            parts.picture(item(ToolButton+i),ownHeader.buttons[i].first);parts.title(item(ToolButton+i),ownHeader.buttons[i].second);setTip(ToolButton+i,ownHeader.buttons[i].second);
        }
    }
    void leaveTool() {
        if(toolBack==View::Search){openSearch(true);return;}
        if(toolBack!=View::Categories){openTasks(false);return;}
        openFeatures();
        auto shown=tiles();
        for(int i=0;i<static_cast<int>(shown.size());++i)if(shown[i].id==toolFeature)SetFocus(item(Tile+i)); // back where it was opened
    }
    void say(const std::wstring& text,bool error) {
        if(view==View::Closed)return;
        if(text.empty()) { // nothing to say any more
            if(!message.empty()){KillTimer(content,Notice);message.clear();messageIsError=false;resizeForView(true);}
            return;
        }
        message=text;messageIsError=error;SetTimer(content,Notice,error?12000:5000,nullptr);
        resizeForView(true);
        alert();
    }
    // Screen readers say the text of the window that raises the alert.
    void titled(const std::wstring& text) {if(windowText(content)!=text)SetWindowTextW(content,text.c_str());}
    void alert() {titled(message.empty()?saveProblem:message);NotifyWinEvent(EVENT_SYSTEM_ALERT,content,OBJID_ALERT,CHILDID_SELF);}
    // Moves what was typed to the editor, where every detail can be set.
    void details() {
        auto text=entryText();NewTask task;
        if(view==View::Capture&&!literal&&!text.empty())task=NewTask(suggestion.title,due,remind&&due?0:-1,suggestion.important);else task.title=text;
        if(task.title.size()>240)task.title.resize(240);
        if(host.notchCompose(task))clearEntry();
    }
    void clearEntry() {
        KillTimer(content,Parse);refreshing=true;SetWindowTextW(entry,L"");refreshing=false;
        suggestion={};options={};literal=false;remind=false;due=0;duplicate=0;duplicateChecked=false;problem.clear();
    }
    void scrollTasks(int next) {
        if(view!=View::Tasks||justCompleted)return;
        next=std::max(0,std::min(next,total-maxRows));
        if(next==first)return;
        first=next;load();arrange();
    }
    void run(const NotchFeature feature,int control) {
        RECT r{};GetWindowRect(item(control),&r);POINT at{r.left,r.bottom};
        bool inFront=GetForegroundWindow()==content;
        activating=true; // menus and dialogs of the feature must not count as a click elsewhere
        try {host.notchRun(feature.id,at);}catch(...){activating=false;throw;}
        activating=false;
        if(view==View::Search){find(false);arrange();}
        else if(view==View::Categories){features=host.notchFeatures();arrange();}
        if(inFront)PostMessageW(content,WM_APP+1,0,0); // the feature may have moved on to another app
    }
    void loadActivity() {
        auto snapshot=host.notchSnapshot();
        powerUrgent=snapshot.power&&snapshot.powerSeconds<=60;
        compact=presentNotch(snapshot);privacy=snapshot.privacy;bird=snapshot.bird;
        lyrics=isMedia(compact.activity)&&!snapshot.mediaLine.empty();
        if(lyrics)compact.label=snapshot.mediaLine;
        std::vector<NotchView> next;
        if(powerUrgent)next.push_back(describeActivity(NotchActivity::Power,snapshot));
        if(snapshot.focus!=FocusPhase::Idle)next.push_back(describeActivity(snapshot.focus==FocusPhase::Focus?NotchActivity::Focus:snapshot.focus==FocusPhase::Break?NotchActivity::Break:NotchActivity::FocusPrompt,snapshot));
        if(snapshot.stopwatch)next.push_back(describeActivity(NotchActivity::Stopwatch,snapshot));
        if(snapshot.power&&!powerUrgent)next.push_back(describeActivity(NotchActivity::Power,snapshot));
        for(const auto& extra:snapshot.extras)
            if(extra.id&&extra.level!=ExtraLevel::Quiet&&next.size()<static_cast<std::size_t>(maxShortcuts))next.push_back(NotchView(extra));
        activities=std::move(next);
        shortcuts.clear();
        for(auto& activity:activities)if(shortcuts.size()<maxShortcuts)shortcuts.push_back({activity,false});
        if(shortcuts.size()<maxShortcuts&&snapshot.focus==FocusPhase::Idle)shortcuts.push_back({NotchView(NotchActivity::Focus,L"Focus"),true});
        if(shortcuts.size()<maxShortcuts&&!snapshot.stopwatch)shortcuts.push_back({NotchView(NotchActivity::Stopwatch,L"Stopwatch"),true});
        media=snapshot.media;mediaPlaying=snapshot.mediaPlaying;canPrevious=snapshot.mediaCanPrevious;canNext=snapshot.mediaCanNext;
        mediaView=media?describeActivity(mediaActivity(snapshot),snapshot):NotchView();
        if(dropHover&&view==View::Closed)compact=describeActivity(NotchActivity::Drop,snapshot);
        // A notch that stepped aside comes back for a moment with something worth seeing.
        bool alert=worthSeeing(snapshot);
        if(alert&&!alerting)tuck.peek(GetTickCount64(),4000);
        alerting=alert;
    }
    void show(View next,bool animate=true) {
        // Between two screens of the same size the new one fades in over the old one, and nothing moves.
        bool typing=homeView()&&(next==View::Capture||view==View::Capture); // the review follows the typing at once
        bool fades=animate&&!typing&&view!=View::Closed&&next!=View::Closed&&shown()&&!animating()&&ui::motionEnabled()&&dissolve.capture(content);
        int oldWidth=targetWidth,oldHeight=targetHeight;
        change(next,animate);
        if(fades&&targetWidth==oldWidth&&targetHeight==oldHeight)dissolve.start();else dissolve.stop();
    }
    void change(View next,bool animate) {
        view=next;
        if(view==View::Closed) {
            message.clear();messageIsError=false;loadActivity();
            // The next visit starts with the usual list. A capture draft is kept separately.
            if(filter!=Filter::All||first){chooseList(Filter::All);load();}
            finding=false;hiddenFocus=0;saveProblem.clear();
        }
        if(view==View::Closed)arrangeWhenClosed(animate);else resizeForView(animate);
        checkTuck(); // an open notch stays; a closed one may step aside again
    }
    void arrangeWhenClosed(bool animate) {
        // The open layout stays until the silhouette has shrunk, then the compact one appears.
        resize(compactWidth(),compactHeight(),animate);
    }
    void resizeForView(bool animate) {
        int w=viewWidth(),h=std::min(viewHeight(),std::max(200,availableHeight()));
        contentWidth=w;targetWidth=w;targetHeight=h;
        arrange();resize(w,h,animate);
    }
    void activate(HWND focusOn) {
        activating=true;
        HWND current=GetForegroundWindow();
        if(current!=content)prior=current;
        SetForegroundWindow(content);SetActiveWindow(content);
        if(focusOn)SetFocus(focusOn);
        activating=false;
    }
    void openTasks(bool typing) {
        if(!shown())return;
        load();loadActivity();
        show(suggestion.any()&&!entryText().empty()&&!literal?View::Capture:View::Tasks);
        activate(typing||rows.empty()?entry:visibleRows()?item(Check):entry);
    }
    void collapse(bool returnFocus,bool away=false) {
        if(view==View::Closed)return;
        resumeUntil=view==View::Tool&&away?GetTickCount64()+120000:0;
        if(justCompleted)finishRow();
        HWND target=prior;prior=nullptr;
        bool hide=temporary;
        show(View::Closed,!hide);
        if(hide){temporary=false;finish();}
        if(returnFocus&&IsWindow(target)&&IsWindowVisible(target)&&!IsIconic(target))SetForegroundWindow(target);
        else if(returnFocus&&GetForegroundWindow()==content) {
            // Hand the keyboard back instead of keeping it on a collapsed notch.
            HWND next=GetWindow(backdrop,GW_HWNDNEXT);
            while(next&&(!IsWindowVisible(next)||IsIconic(next)||(GetWindowLongPtrW(next,GWL_EXSTYLE)&(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE))))next=GetWindow(next,GW_HWNDNEXT);
            if(next)SetForegroundWindow(next);
        }
    }
    // Quick capture ------------------------------------------------------------------------
    void parse() {
        KillTimer(content,Parse);
        if(composing()){SetTimer(content,Parse,250,nullptr);return;}
        std::wstring text=entryText();
        duplicate=0;duplicateChecked=false;message.clear();messageIsError=false;problem.clear();due=0;saveProblem.clear();
        auto now=currentTime();auto today=civilDate(localTaskTime(now));
        suggestion=capture::parse(text,today,options);
        if(text.empty()){options={};literal=false;remind=false;}
        if(!literal&&!text.empty()) {
            if(suggestion.invalid)problem=L"That date or time doesn't exist. Edit it or remove it.";
            else if(suggestion.conflict)problem=L"Two different dates or times. Keep only one.";
            else if(suggestion.hasDate&&!suggestion.hasTime)problem=L"Add a time, or remove the date.";
            else if(suggestion.hasTime&&!suggestion.hasDate)problem=L"Add a day, or remove the time.";
            else if(suggestion.hasDate) {
                SYSTEMTIME local{};local.wYear=static_cast<WORD>(suggestion.date.year);local.wMonth=static_cast<WORD>(suggestion.date.month);local.wDay=static_cast<WORD>(suggestion.date.day);
                local.wHour=static_cast<WORD>(suggestion.hour);local.wMinute=static_cast<WORD>(suggestion.minute);local.wSecond=static_cast<WORD>(suggestion.second);
                try {due=taskTimeFromLocal(local);if(due<=now){remind=false;problem=L"This time has already passed.";}}
                catch(const std::exception& e){problem=fromUtf8(e.what());}
            }
        }
        if(!due)remind=false;
        if(view==View::Tasks||view==View::Capture) {
            View next=!text.empty()&&!literal&&suggestion.any()?View::Capture:View::Tasks;
            if(next!=view)show(next);else arrange();
        }
    }
    bool composing() const {
        HIMC context=ImmGetContext(entry);if(!context)return false;
        bool active=ImmGetCompositionStringW(context,GCS_COMPSTR,nullptr,0)>0;
        ImmReleaseContext(entry,context);return active;
    }
    void fail(const std::exception& error) {
        std::wstring text=L"Something went wrong. Your text is still here.";
        try {text=fromUtf8(error.what());}catch(...){}
        fail(text);
    }
    void fail(const std::wstring& text) {
        message=text;messageIsError=true;SetTimer(content,Notice,12000,nullptr);
        if(view!=View::Closed)resizeForView(true);
        alert();
    }
    void submit(bool anyway) {
        parse();
        std::wstring text=entryText();
        NewTask task;
        bool parsed=view==View::Capture&&!literal;
        if(parsed) {
            bool unresolved=suggestion.invalid||suggestion.conflict||suggestion.hasDate!=suggestion.hasTime||(suggestion.hasDate&&!due);
            if(unresolved){SetFocus(entry);MessageBeep(MB_ICONWARNING);return;}
            task=NewTask(suggestion.title,due,remind&&due?0:-1,suggestion.important);
            if(suggestion.title.empty()){fail(L"Give your task a name first.");SetFocus(entry);return;}
        } else task.title=text;
        task.title=validatedTitle(task.title);
        if(!anyway&&!duplicateChecked) {
            duplicateChecked=true;duplicate=host.notchDuplicate(task.title,task.dueAt);
            if(duplicate){view=View::Capture;message.clear();messageIsError=false;resizeForView(true);SetFocus(item(Existing));return;}
        }
        try {host.notchAdd(task);}
        catch(const std::exception& error) { // the text stays, and Enter tries again
            try {saveProblem=fromUtf8(error.what());}catch(...){saveProblem=L"Something went wrong.";}
            message.clear();resizeForView(true);SetFocus(entry);
            alert();return;
        }
        chooseList(Filter::All); // so the new task can be seen
        // Saved. From here on, never repeat the write.
        clearEntry();saveProblem.clear();message.clear();messageIsError=false;
        load();loadActivity();
        if(temporary||returnAfterSave){returnAfterSave=false;collapse(true);return;}
        show(View::Tasks);SetFocus(entry);
    }
    bool returnAfterSave=false;
    void append(const std::wstring& word) {
        auto text=entryText();
        if(!text.empty()&&!std::iswspace(text.back()))text+=L' ';
        text+=word;
        SetWindowTextW(entry,text.c_str());SendMessageW(entry,EM_SETSEL,text.size(),text.size());SetFocus(entry);parse();
    }
    // Commands -----------------------------------------------------------------------------
    void finishRow() {
        KillTimer(content,RowDone);justCompleted=0;
        int focused=GetFocus()?GetDlgCtrlID(GetFocus()):0;
        load();loadActivity();
        if(view==View::Tasks) {
            resizeForView(true);
            // Move focus to the next available task, or to the entry when none are left.
            if(GetForegroundWindow()==content&&(focused>=Check&&focused<Check+maxRows)) {
                int row=std::min(focused-Check,visibleRows()-1);
                SetFocus(row>=0?item(Check+row):entry);
            }
        }
    }
    void openCompact() {
        if(host.notchResume())return;
        if(resumeUntil>GetTickCount64()&&IsWindow(tool)){openTool(tool,nullptr,toolFeature,false);return;}
        auto activity=compact.activity;
        switch(activity) {
        case NotchActivity::Focus:case NotchActivity::Break:case NotchActivity::FocusPrompt:case NotchActivity::Stopwatch:case NotchActivity::Power:case NotchActivity::Prayer:case NotchActivity::Due:case NotchActivity::Shelved:host.notchOpenActivity(activity);break;
        case NotchActivity::Extra:host.notchOpenExtra(compact.extra);break;
        default:openTasks(false);
        }
    }
    void command(int id) {
        if(id>=Check&&id<Check+maxRows) {
            int row=id-Check;if(justCompleted||row>=static_cast<int>(rows.size()))return;
            TaskId task=rows[row].id;
            host.notchComplete(task);
            justCompleted=task;arrange();SetTimer(content,RowDone,380,nullptr);return;
        }
        if(id>=Title&&id<Title+maxRows){int row=id-Title;if(!justCompleted&&row<static_cast<int>(rows.size()))host.notchOpenTask(rows[row].id);return;}
        if(id>=Star&&id<Star+maxRows){int row=id-Star;if(!justCompleted&&row<static_cast<int>(rows.size())){host.notchStar(rows[row].id);load();resizeForView(true);}return;}
        if(id>=Activity&&id<Activity+maxShortcuts) {
            int index=id-Activity;if(index>=static_cast<int>(shortcuts.size()))return;
            auto shortcut=shortcuts[index];auto kind=shortcut.view.activity;
            if(kind==NotchActivity::Extra)host.notchOpenExtra(shortcut.view.extra);
            else host.notchOpenActivity(kind==NotchActivity::Stopwatch||kind==NotchActivity::Power?kind:NotchActivity::Focus);
            return;
        }
        if(id>=ListTab&&id<ListTab+listCountTotal){openList(listNames[id-ListTab].filter);return;}
        if(id>=ToolButton&&id<ToolButton+maxToolButtons){if(view==View::Tool)SendMessageW(tool,ui::toolPickMessage,ui::firstToolButton+id-ToolButton,0);return;}
        if(id>=Tile&&id<Tile+maxTiles){auto shown=tiles();if(id-Tile<static_cast<int>(shown.size()))run(shown[id-Tile],id);return;}
        if(id>=CategoryTab&&id<CategoryTab+notchCategories){openCategory(static_cast<NotchCategory>(id-CategoryTab));return;}
        if(id>=ToolTab&&id<ToolTab+maxTabs) {
            int index=id-ToolTab;if(headerIsOwn){if(index<toolTabCount())SendMessageW(tool,ui::toolPickMessage,index,0);return;}
            if(index>=static_cast<int>(toolTabs.size())||toolTabs[index].id==toolFeature)return;
            int before=toolFeature;run(toolTabs[index],id);
            if(toolFeature==before&&view==View::Tool)for(int i=0;i<static_cast<int>(toolTabs.size());++i)if(toolTabs[i].id==before)parts.choose(item(ToolTab+i)); // it did not open
            return;
        }
        if(id>=Result&&id<Result+resultColumns*resultRows) {
            int column=(id-Result)/resultRows,row=(id-Result)%resultRows;if(!finding||row>=shownResults(column))return;
            if(column==2)host.notchOpenTask(foundTasks[row].id);else run(foundFeatures[column][foundFirst[column]+row],id);
            return;
        }
        if(id>=MoreResults&&id<MoreResults+resultColumns) { // the next ones, then the first again
            int column=id-MoreResults;bool last=foundFirst[column]+resultRows>=foundCount[column];
            scrollResults(column,last?0:foundFirst[column]+resultRows);return;
        }
        switch(id) {
        case Main:openCompact();break;
        case MediaInfo:case MediaToggle:case MediaPrevious:case MediaNext:
            host.notchMedia(id==MediaPrevious?MediaCommand::Previous:id==MediaNext?MediaCommand::Next:MediaCommand::Toggle);
            SetTimer(content,Feedback,450,nullptr); // the app answers in a moment; show it without waiting a second
            break;
        case AllFeatures:openFeatures();break;
        case OpenSearch:openSearch();break;
        case MiniAdd:openTasks(true);break;
        case Close:collapse(true);break;
        case Quit:host.notchExit();break;
        case ShowTasks:load();loadActivity();show(View::Tasks);SetFocus(entry);break;
        case EntryAdd:if(blank(entryText()))details();else submit(false);break;
        case Add:submit(false);break;
        case Details:parse();details();break;
        case Back:if(view==View::Search)leaveSearch();else SendMessageW(tool,WM_CLOSE,0,0);break;
        case Pin:pin(tool,!pinned());arrange();break;
        case Anyway:submit(true);break;
        case Existing:{auto task=duplicate;duplicate=0;host.notchOpenTask(task);break;}
        case Keep:literal=true;due=0;remind=false;problem.clear();submit(false);break;
        case When:options.ignoreWhen=true;parse();SetFocus(entry);break;
        case Important:options.ignoreImportant=true;parse();SetFocus(entry);break;
        case Remind:remind=!remind;resizeForView(false);SetFocus(item(Remind));break;
        case AssistA:case AssistB:case AssistC:append(chipText(id));break;
        case Undo:host.notchUndo();load();loadActivity();resizeForView(true);if(!IsWindowEnabled(item(Undo)))SetFocus(entry);break;
        }
    }
    void contextMenu(HWND source,LPARAM position) {
        int id=source?GetDlgCtrlID(source):0,row=-1;
        for(int base:{int(Check),int(Title),int(Star)})if(id>=base&&id<base+maxRows)row=id-base;
        POINT point{GET_X_LPARAM(position),GET_Y_LPARAM(position)};
        if(point.x==-1&&point.y==-1){RECT r{};GetWindowRect(source?source:content,&r);point={r.left+px(20),r.bottom};}
        HMENU menu=CreatePopupMenu();if(!menu)return;
        Task task;bool hasTask=view==View::Tasks&&row>=0&&row<static_cast<int>(rows.size());
        if(hasTask) {
            task=rows[row];
            if(!task.completed)AppendMenuW(menu,MF_STRING,1,L"Start focus");
            AppendMenuW(menu,MF_STRING,5,L"Edit\tF2");AppendMenuW(menu,MF_STRING,2,task.completed?L"Reopen":L"Complete");
            AppendMenuW(menu,MF_STRING,3,task.starred?L"Unmark important\tCtrl+S":L"Mark important\tCtrl+S");AppendMenuW(menu,MF_STRING,6,L"Delete\tDel");
            AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        }
        AppendMenuW(menu,MF_STRING,8,L"New task");AppendMenuW(menu,MF_STRING,7,L"Search\tCtrl+K");AppendMenuW(menu,MF_STRING,4,L"Hide notch");
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,9,L"Exit Perch");
        activating=true;
        SetForegroundWindow(content);
        int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,point.x,point.y,0,content,nullptr);
        DestroyMenu(menu);PostMessageW(content,WM_NULL,0,0);
        activating=false;
        if(choice==1)host.notchFocusTask(task.id,task.title);
        else if(choice==2||choice==3)command((choice==2?int(Check):int(Star))+row);
        else if(choice==8)host.notchCompose(NewTask());
        else if(choice==4){collapse(false);host.notchHide();}
        else if(choice==5)host.notchOpenTask(task.id);
        else if(choice==6){host.notchDelete(task.id);load();loadActivity();resizeForView(true);}
        else if(choice==7)openSearch();
        else if(choice==9)host.notchExit();
        else if(view==View::Closed&&GetForegroundWindow()==content&&IsWindow(prior))SetForegroundWindow(prior);
    }
    // Drawing ------------------------------------------------------------------------------
    void ringCheck(HDC dc,int x,int y,int size,COLORREF c) {
        Gdiplus::Graphics graphics(dc);graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float s=static_cast<float>(px(size)),left=static_cast<float>(px(x)),top=static_cast<float>(px(y));
        Gdiplus::Pen pen(ui::color(c),s/9);pen.SetStartCap(Gdiplus::LineCapRound);pen.SetEndCap(Gdiplus::LineCapRound);pen.SetLineJoin(Gdiplus::LineJoinRound);
        graphics.DrawArc(&pen,left+s*.07f,top+s*.07f,s*.86f,s*.86f,10.f,285.f);
        Gdiplus::PointF points[]={{left+s*.31f,top+s*.49f},{left+s*.47f,top+s*.65f},{left+s*.88f,top+s*.22f}};
        graphics.DrawLines(&pen,points,3);
    }
    void text(HDC dc,const std::wstring& value,int x,int y,int w,int h,HFONT font,COLORREF color,UINT flags=DT_LEFT) {
        if(ui::startsRightToLeft(value))flags|=DT_RTLREADING;
        ui::label(dc,value,{px(x),px(y),px(x+w),px(y+h)},font,color,flags);
    }
    // Up to two lines, in the middle of the header.
    void note(HDC dc,int x,int right) {
        int top=frame().headerY;RECT room{px(x),px(top),px(right),px(top+ui::compact::headerHeight)},needed=room;
        UINT flags=DT_WORDBREAK|DT_NOPREFIX|DT_EDITCONTROL|DT_END_ELLIPSIS|(ui::startsRightToLeft(message)?DT_RTLREADING:0);
        auto old=SelectObject(dc,smallFont);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,messageIsError?shell.salmon:shell.mist);
        DrawTextW(dc,message.c_str(),-1,&needed,flags|DT_CALCRECT);
        room.top+=std::max(0L,(room.bottom-room.top-(needed.bottom-needed.top))/2);
        DrawTextW(dc,message.c_str(),-1,&room,flags);SelectObject(dc,old);
    }
    void paintCompact(HDC dc) {
        namespace c=ui::compact;auto shape=frame();int y=shape.headerY,inner=shape.inner();
        auto end=[&](int buttons){return c::inset+c::headerButtonX(inner,buttons-1)-c::gap;};
        if(view==View::Categories||homeView()) {
            ui::brandMark(dc,static_cast<float>(px(c::inset)),static_cast<float>(px(y+5)),static_cast<float>(px(26)),shell.highContrast?shell.mist:shell.seafoam,shell.charcoal);
            if(noting())note(dc,c::inset+c::categoryStart+c::tabPadding,end(homeView()?5:4));
        } else if(view==View::Tool) {
            int x=c::inset+c::toolTitle;
            if(noting()){note(dc,x,end(toolButtons()));return;}
            auto name=toolTitle();int w=textWidth(name,strong);
            text(dc,name,x,y,!toolTabCount()?end(toolButtons())-x:w+2,c::headerHeight-1,strong,shell.mist);
            if(toolTabCount())ui::fill(dc,{px(x+w+c::tabPadding),px(y+9),px(x+w+c::tabPadding)+std::max(1,px(1)),px(y+27)},shell.divider);
        } else {
            int x=c::inset+c::toolTitle,right=searchRight();
            RECT box{px(x),px(y),px(right),px(y+c::headerHeight)};
            ui::rounded(dc,box,static_cast<float>(px(c::rowRadius)),shell.slate,shell.slate);
            ui::outlined(dc,box,static_cast<float>(px(c::rowRadius)),GetFocus()==finder?shell.seafoam:shell.border,static_cast<float>(dpi)/96*1.5f);
            ui::icon(dc,ui::Icon::Search,static_cast<float>(px(x+12)),static_cast<float>(px(y+9)),static_cast<float>(px(18)),shell.silver);
            auto hint=searchNote();int hintWidth=textWidth(hint,smallFont);
            if(noting())note(dc,std::max(right-14-hintWidth-4,right-14-(right-14-x-40)*2/3),right-14);
            else if(!hint.empty())text(dc,hint,right-14-hintWidth,y,hintWidth+2,c::headerHeight-1,smallFont,shell.silver);
            if(!finding)text(dc,L"Type a few letters to find a tool, a setting or a task.",c::inset,shape.contentY,inner,c::contentHeight,smallFont,shell.silver,DT_CENTER);
            else if(!foundCount[0]&&!foundCount[1]&&!foundCount[2])text(dc,L"Nothing matches. Try another word.",c::inset,shape.contentY,inner,c::contentHeight,smallFont,shell.silver,DT_CENTER);
            else for(int column=0;column<resultColumns;++column) {
                auto span=c::column(inner,resultColumns,column);
                text(dc,resultNames[column],c::inset+span.x+2,shape.contentY,120,18,smallStrong,shell.silver);
                if(!foundCount[column])text(dc,column==0?L"No tools":column==1?L"No settings":L"No tasks",c::inset+span.x+2,shape.contentY+resultTop,span.width,resultHeight,smallFont,shell.disabled);
            }
        }
    }
    void paintHome(HDC dc) {
        namespace c=ui::compact;auto shape=frame();int y=shape.contentY,left=c::inset,tasks=left+taskX,width=shape.inner()-taskX;
        bool wrong=!saveProblem.empty();
        RECT box{px(left),px(y),px(left+entryWidth),px(y+c::rowHeight)};float corner=static_cast<float>(px(c::cardRadius)),scale=static_cast<float>(dpi)/96;
        ui::rounded(dc,box,corner,shell.slate,shell.slate);
        bool focused=GetFocus()==entry;ui::outlined(dc,box,corner,wrong?shell.salmon:focused?shell.seafoam:shell.border,wrong||focused?scale*1.5f:scale);
        RECT card{px(left),px(y+c::rowStep),px(left+entryWidth),px(y+c::rowStep+c::rowHeight)};float round=static_cast<float>(px(c::rowRadius));
        if(wrong) {
            ui::rounded(dc,card,round,shell.p.dangerField,shell.highContrast?shell.border:shell.p.dangerField);
            ui::icon(dc,ui::Icon::Alert,static_cast<float>(px(left+12)),static_cast<float>(px(y+c::rowStep+12)),static_cast<float>(px(20)),shell.salmon);
            text(dc,L"Not saved. Your text is kept.",left+42,y+c::rowStep+4,entryWidth-50,18,smallFont,shell.mist);
            text(dc,L"Press Enter to try again",left+42,y+c::rowStep+21,entryWidth-50,18,smallFont,shell.salmon);
        } else if(mediaShown()){ui::rounded(dc,card,round,shell.slate,shell.highContrast?shell.border:shell.slate);if(shell.glass)ui::glassEdge(dc,card,round,scale);}
        if(view==View::Tasks&&!visibleRows()) {
            const auto& list=listName();bool none=!counts.all;int middle=tasks+17,room=width-17;
            ui::icon(dc,ui::Icon::Completed,static_cast<float>(px(middle+room/2.-11)),static_cast<float>(px(y+14)),static_cast<float>(px(22)),shell.seafoam);
            text(dc,none?L"Add your first task":list.nothing,middle,y+40,room,20,strong,shell.mist,DT_CENTER);
            text(dc,none?listNames[0].hint:list.hint,middle,y+62,room,17,smallFont,shell.silver,DT_CENTER);
        } else if(view==View::Capture) {
            // The task as it will be saved, and what still needs an answer.
            auto title=literal||(duplicate&&!suggestion.any())?entryText():suggestion.title;
            auto trouble=duplicate?L"":problem;int note=trouble.empty()?0:std::min(width-120,textWidth(trouble,smallFont)+2);
            text(dc,title.empty()?L"Type a task name":title,tasks+2,y+2,width-2-(note?note+12:0),26,strong,title.empty()?shell.silver:shell.mist);
            if(note)text(dc,trouble,tasks+width-note,y+2,note,26,smallFont,shell.salmon);
            if(duplicate)text(dc,L"You already have this unfinished task.",tasks+2,y+34,width-2,chipHeight,smallFont,shell.amber);
        }
    }
    void paint(HDC dc) {
        RECT client{};GetClientRect(content,&client);ui::fill(dc,client,shell.charcoal);
        if(view==View::Closed)return;
        paintCompact(dc);if(homeView())paintHome(dc);
    }
    // Draws each digit in a cell of equal width so the colon and edges stay still.
    void digits(HDC dc,const std::wstring& value,int left,int h,HFONT font,COLORREF color) {
        auto old=SelectObject(dc,font);std::vector<int> cells;
        for(wchar_t c:value) {
            SIZE size{};wchar_t cell=c>=L'0'&&c<=L'9'?L'0':c;GetTextExtentPoint32W(dc,&cell,1,&size);
            cells.push_back(size.cx);
        }
        SelectObject(dc,old);
        int x=px(left);
        for(std::size_t i=0;i<value.size();++i) {
            int w=cells[i];RECT r{x,0,x+w,px(h)};
            ui::label(dc,std::wstring(1,value[i]),r,font,color,DT_CENTER|DT_NOCLIP);x+=w;
        }
    }
    // Amber while an app uses the microphone and green for the camera, at the notch's far end.
    void privacyDots(HDC dc,int w) {
        Gdiplus::Graphics g(dc);g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float size=static_cast<float>(px(6)),x=static_cast<float>(px(w-6))-size,y=static_cast<float>(px(5));
        for(int bit:{static_cast<int>(NotchSnapshot::Camera),static_cast<int>(NotchSnapshot::Microphone)})if(privacy&bit) {
            Gdiplus::SolidBrush brush(ui::color(bit==NotchSnapshot::Camera?shell.seafoam:shell.amber));
            g.FillEllipse(&brush,x,y,size,size);x-=size+static_cast<float>(px(3));
        }
    }
    void drawActivity(HDC dc,const NotchView& value,int x,int w,int h,HFONT labelFont,HFONT valueFont) {
        int size=20;
        float ix=static_cast<float>(px(x)),iy=static_cast<float>(px((h-size)/2.)),s=static_cast<float>(px(size));
        COLORREF tint=value.activity==NotchActivity::Due||value.activity==NotchActivity::Break||value.activity==NotchActivity::FocusPrompt||value.activity==NotchActivity::MediaPaused?shell.amber:value.activity==NotchActivity::Power?shell.salmon:shell.seafoam;
        if(value.activity==NotchActivity::Extra)tint=value.tint==ExtraTint::Warning?shell.amber:value.tint==ExtraTint::Danger?shell.salmon:shell.seafoam;
        switch(value.activity) {
        case NotchActivity::Idle:if(!markless)ui::brandMark(dc,ix-px(1),iy-px(1),s+px(2),shell.highContrast?shell.mist:tint,shell.charcoal);break;
        case NotchActivity::Done:ringCheck(dc,x,(h-size)/2,size,tint);break;
        case NotchActivity::Stopwatch:ui::icon(dc,ui::Icon::Stopwatch,ix,iy,s,tint);break;
        case NotchActivity::Power:ui::icon(dc,ui::Icon::Power,ix,iy,s,tint);break;
        case NotchActivity::Prayer:ui::icon(dc,ui::Icon::Prayer,ix,iy,s,tint);break;
        case NotchActivity::Audio:ui::icon(dc,ui::Icon::Note,ix,iy,s,tint);break;
        case NotchActivity::Video:ui::icon(dc,ui::Icon::Video,ix,iy,s,tint);break;
        case NotchActivity::MediaPaused:ui::icon(dc,ui::Icon::Pause,ix,iy,s,tint);break;
        case NotchActivity::Shelved:ui::icon(dc,ui::Icon::Shelf,ix,iy,s,tint);break;
        case NotchActivity::Drop:ui::icon(dc,ui::Icon::Drop,ix,iy,s,tint);break;
        case NotchActivity::Due:ui::icon(dc,ui::Icon::Alarm,ix,iy,s,tint);break;
        case NotchActivity::Break:ui::icon(dc,ui::Icon::Break,ix,iy,s,tint);break;
        case NotchActivity::FocusPrompt:ui::icon(dc,host.notchFocus().phase()==FocusPhase::BreakPrompt?ui::Icon::Break:ui::Icon::Focus,ix,iy,s,tint);break;
        case NotchActivity::Extra:ui::icon(dc,static_cast<ui::Icon>(value.icon),ix,iy,s,tint);break;
        default:ui::icon(dc,ui::Icon::Focus,ix,iy,s,tint);
        }
        int tx=x+size+10,lw=textWidth(value.label,labelFont),space=value.label.empty()?0:8;if(!space)lw=0;
        bool timed=!value.value.empty();
        text(dc,value.label,tx,0,std::min(lw+2,w-size-10),h,labelFont,timed?shell.silver:shell.mist);
        if(timed&&tx+lw+space<x+w) {
            if(value.value.find(L':')!=std::wstring::npos)digits(dc,value.value,tx+lw+space,h,valueFont,shell.mist);
            else text(dc,value.value,tx+lw+space,0,x+w-tx-lw-space,h,valueFont,shell.mist);
        }
    }
    void drawButton(const DRAWITEMSTRUCT& raw) {
        RECT r=raw.rcItem;HDC dc=CreateCompatibleDC(raw.hDC);
        HBITMAP bitmap=CreateCompatibleBitmap(raw.hDC,r.right,r.bottom);auto oldBitmap=SelectObject(dc,bitmap);
        int id=static_cast<int>(raw.CtlID);
        bool pressed=(raw.itemState&ODS_SELECTED)!=0,disabled=(raw.itemState&ODS_DISABLED)!=0;
        double heat=disabled?0:pressed?1:fades.value(raw.hwndItem);bool hot=heat>0;
        bool inEntry=id==EntryAdd,onCard=homeView()&&id>=MediaInfo&&id<=MediaNext;
        ui::fill(dc,r,inEntry||onCard?shell.slate:shell.charcoal);
        int w=MulDiv(r.right,96,dpi),h=MulDiv(r.bottom,96,dpi);
        COLORREF hover=shell.highContrast?shell.charcoal:ui::blend(onCard?shell.slate:shell.charcoal,onCard?shell.p.raised:shell.slate,heat);
        auto soft=[&](int radius){if(hot||pressed)ui::rounded(dc,r,static_cast<float>(px(radius)),hover,hover,false);};
        auto glyph=[&](ui::Icon kind,int size,COLORREF c,bool solid=false) {
            ui::icon(dc,kind,static_cast<float>(px((w-size)/2.)),static_cast<float>(px((h-size)/2.)),static_cast<float>(px(size)),c,solid);
        };
        if(id>=Check&&id<Check+maxRows) {
            int row=id-Check;bool done=row<static_cast<int>(rows.size())&&(rows[row].completed!=(rows[row].id==justCompleted));
            RECT circle{px(8),px(7),px(26),px(25)};
            ui::rounded(dc,circle,static_cast<float>(px(9)),done?shell.seafoam:hot?hover:shell.charcoal,done?shell.seafoam:ui::blend(shell.silver,shell.seafoam,heat));
            if(done||hot)ui::icon(dc,ui::Icon::Check,static_cast<float>(px(11)),static_cast<float>(px(10)),static_cast<float>(px(12)),done?shell.ink:ui::blend(hover,shell.seafoam,heat));
        } else if(id>=Title&&id<Title+maxRows) {
            int row=id-Title;
            if(row<static_cast<int>(rows.size())) {
                const Task& task=rows[row];bool done=task.completed!=(task.id==justCompleted);soft(8);
                text(dc,task.title,6,0,titleRoom(task,w),h-1,normal,done?shell.silver:shell.mist);
                if(task.dueAt) {
                    auto due=dueText(task);int dueWidth=textWidth(due,smallFont),x=w-4-dueWidth;
                    COLORREF c=task.completed?shell.silver:task.dueAt<currentTime()?shell.amber:shell.seafoam;
                    if(task.repeat)ui::icon(dc,ui::Icon::Sync,static_cast<float>(px(x-18)),static_cast<float>(px((h-13)/2.)),static_cast<float>(px(13)),c);
                    text(dc,due,x,0,dueWidth+2,h-1,smallFont,c);
                }
            }
        } else if(id>=Star&&id<Star+maxRows) {
            int row=id-Star;bool starred=row<static_cast<int>(rows.size())&&rows[row].starred;soft(8);
            ui::icon(dc,ui::Icon::Star,static_cast<float>(px(8)),static_cast<float>(px(7)),static_cast<float>(px(18)),starred?shell.amber:shell.silver,starred);
        } else if(id>=Activity&&id<Activity+maxShortcuts) {
            int index=id-Activity;
            ui::rounded(dc,r,static_cast<float>(px(ui::compact::rowRadius)),ui::blend(shell.slate,shell.p.raised,heat),shell.highContrast?shell.border:ui::blend(shell.slate,shell.p.raised,heat));
            if(shell.glass)ui::glassEdge(dc,r,static_cast<float>(px(ui::compact::rowRadius)),std::max(1.f,static_cast<float>(dpi)/96));
            if(index<static_cast<int>(shortcuts.size())) {
                auto value=shortcuts[index].view;if(!value.value.empty())value.label.clear(); // its icon says what it is, and the button's name too
                drawActivity(dc,value,14,w-20,h,smallFont,strong);
            }
        } else switch(id) {
        case MediaInfo: {
            soft(ui::compact::rowRadius);auto value=mediaView;value.value.clear();
            value.label=shortened(value.label,smallFont,w-46);
            drawActivity(dc,value,14,w-14,h,smallFont,strong);break;}
        case MediaPrevious:case MediaToggle:case MediaNext: {
            soft(10);
            auto kind=id==MediaPrevious?ui::Icon::Previous:id==MediaNext?ui::Icon::Next:mediaPlaying?ui::Icon::Pause:ui::Icon::Play;
            COLORREF c=disabled?(shell.highContrast?GetSysColor(COLOR_GRAYTEXT):shell.divider):id==MediaToggle?shell.seafoam:shell.mist;
            glyph(kind,id==MediaToggle?18:15,c);break;}
        case Main: {
            int left=12;
            if(bird&&view==View::Closed&&!birdDragging) {
                drawBird(dc,static_cast<float>(px(10)),static_cast<float>(px((targetHeight-24)/2.)),static_cast<float>(px(24)),static_cast<BirdMood>(bird),shell.seafoam,shell.ink,shell.seafoam);
                left+=birdWidth();
            }
            markless=bird&&view==View::Closed&&compact.activity==NotchActivity::Idle;
            drawActivity(dc,compactFitted(),left,w-left,targetHeight,normal,strong);markless=false;
            if(privacy&&view==View::Closed)privacyDots(dc,w);break;
        }
        case MiniAdd:
            if(view==View::Closed)ui::fill(dc,{0,px(11),std::max(1,px(1)),px(targetHeight-11)},shell.divider);
            ui::icon(dc,ui::Icon::Add,static_cast<float>(px(13)),static_cast<float>(px((targetHeight-18)/2.)),static_cast<float>(px(18)),ui::blend(shell.seafoam,shell.mist,heat));break;
        case EntryAdd:ui::rounded(dc,r,static_cast<float>(px(14)),pressed?blend(shell.seafoam,shell.charcoal,30):ui::blend(shell.seafoam,shell.mist,.25*heat),shell.seafoam,false);glyph(ui::Icon::Plus,18,shell.ink);break;
        case When:case Important:case Remind:case AssistA:case AssistB:case AssistC: {
            bool amber=id==Important,quiet=id==AssistA||id==AssistB||id==AssistC||(id==Remind&&!remind);
            bool wrong=id==When&&!due;
            COLORREF fore=wrong?shell.salmon:amber?shell.amber:quiet?shell.silver:shell.seafoam,back=amber?shell.amberChip:quiet||wrong?shell.slate:shell.greenChip;
            ui::rounded(dc,r,static_cast<float>(px(ui::compact::partRadius)),ui::blend(back,shell.mist,.12*heat),shell.highContrast?fore:ui::blend(back,fore,heat),hot||shell.highContrast);
            int x=11;
            if(id==Important){ui::icon(dc,ui::Icon::Star,static_cast<float>(px(10)),static_cast<float>(px((h-15)/2.)),static_cast<float>(px(15)),fore,true);x=31;}
            text(dc,chipText(id),x,0,w-x,h-1,smallFont,fore);
            if(id==When||id==Important)ui::icon(dc,ui::Icon::Close,static_cast<float>(px(w-23)),static_cast<float>(px((h-13)/2.)),static_cast<float>(px(13)),fore);
            break;}
        }
        if((raw.itemState&ODS_FOCUS)&&!(SendMessageW(raw.hwndItem,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS)) {
            RECT ring=r;bool row=id>=Check&&id<Star+maxRows,card=(id>=Activity&&id<Activity+maxShortcuts)||(id==MediaInfo&&onCard);
            int corner=id==EntryAdd?14:card?12:row?8:10;
            if(id==Main||id==MiniAdd){ring.top+=px(5);ring.bottom-=px(3);ring.left+=px(3);}
            ringOutline(dc,ring,static_cast<float>(px(corner)),static_cast<float>(std::max(2,px(2))),inEntry?shell.mist:shell.seafoam);
        }
        BitBlt(raw.hDC,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);
        SelectObject(dc,oldBitmap);DeleteObject(bitmap);DeleteDC(dc);
    }
    static COLORREF blend(COLORREF a,COLORREF b,int percent) {
        auto mix=[&](int x,int y){return (x*(100-percent)+y*percent)/100;};
        return RGB(mix(GetRValue(a),GetRValue(b)),mix(GetGValue(a),GetGValue(b)),mix(GetBValue(a),GetBValue(b)));
    }
    static void ringOutline(HDC dc,const RECT& r,float radius,float thickness,COLORREF c) {
        Gdiplus::Graphics graphics(dc);graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float inset=thickness/2,x=r.left+inset,y=r.top+inset,w=r.right-r.left-thickness,h=r.bottom-r.top-thickness;
        float d=std::min(radius*2,std::min(w,h));
        Gdiplus::GraphicsPath path;
        path.AddArc(x,y,d,d,180.f,90.f);path.AddArc(x+w-d,y,d,d,270.f,90.f);path.AddArc(x+w-d,y+h-d,d,d,0.f,90.f);path.AddArc(x,y+h-d,d,d,90.f,90.f);
        path.CloseFigure();Gdiplus::Pen pen(ui::color(c),thickness);graphics.DrawPath(&pen,&path);
    }
    // Windows ------------------------------------------------------------------------------
    static LRESULT CALLBACK buttonProcedure(HWND hwnd,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data) {
        auto self=reinterpret_cast<Impl*>(data);
        if(message==WM_MOUSEMOVE) {
            if(!GetPropW(hwnd,L"Perch.Hover")){SetPropW(hwnd,L"Perch.Hover",reinterpret_cast<HANDLE>(1));self->fades.set(hwnd,true);}
            TRACKMOUSEEVENT trackEvent{sizeof(trackEvent),TME_LEAVE,hwnd,0};TrackMouseEvent(&trackEvent);
        }
        if(message==WM_MOUSELEAVE&&!ui::pointerStillOver(hwnd)){RemovePropW(hwnd,L"Perch.Hover");self->fades.set(hwnd,false);}
        if(message==WM_ERASEBKGND)return 1;
        // In the closed notch the media buttons work without taking the keyboard from the app in use.
        int id=GetDlgCtrlID(hwnd);
        // The bird on the closed notch can be dragged down to the dock. A press that does not move is a click as before.
        if(id==Main&&(self->birdPress||(self->view==View::Closed&&self->bird))) {
            POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};
            if(message==WM_LBUTTONDOWN&&!self->birdPress&&p.x<self->px(38)){self->birdPress=true;self->birdDragging=false;self->birdAt=p;SetCapture(hwnd);return 0;}
            if(self->birdPress) {
                if(message==WM_MOUSEMOVE) {
                    if(!self->birdDragging&&(std::abs(p.x-self->birdAt.x)>GetSystemMetrics(SM_CXDRAG)||std::abs(p.y-self->birdAt.y)>GetSystemMetrics(SM_CYDRAG))) {
                        self->birdDragging=true;self->birdDrag.begin(static_cast<BirdMood>(self->bird),self->dpi);InvalidateRect(hwnd,nullptr,FALSE);
                    }
                    if(self->birdDragging){POINT at{};GetCursorPos(&at);self->birdDrag.follow(at);}
                    return 0;
                }
                if(message==WM_LBUTTONUP){self->endBirdDrag(hwnd,true);return 0;}
                if(message==WM_CAPTURECHANGED){self->endBirdDrag(hwnd,false);return 0;}
            }
        }
        if(self->view==View::Closed&&id>=MediaPrevious&&id<=MediaNext) {
            if(message==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
            if(message==WM_LBUTTONDOWN||message==WM_LBUTTONDBLCLK){SetCapture(hwnd);SendMessageW(hwnd,BM_SETSTATE,TRUE,0);return 0;}
            if(message==WM_LBUTTONUP&&GetCapture()==hwnd) {
                ReleaseCapture();SendMessageW(hwnd,BM_SETSTATE,FALSE,0);
                POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};RECT r{};GetClientRect(hwnd,&r);
                if(PtInRect(&r,p)&&IsWindowEnabled(hwnd))PostMessageW(self->content,WM_COMMAND,MAKEWPARAM(id,BN_CLICKED),reinterpret_cast<LPARAM>(hwnd));
                return 0;
            }
        }
        if(message==WM_NCDESTROY){RemovePropW(hwnd,L"Perch.Hover");RemoveWindowSubclass(hwnd,buttonProcedure,1);}
        return DefSubclassProc(hwnd,message,w,l);
    }
    static LRESULT CALLBACK entryProcedure(HWND hwnd,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data) {
        auto self=reinterpret_cast<Impl*>(data);
        LRESULT result=DefSubclassProc(hwnd,message,w,l);
        if(message==WM_SETFOCUS||message==WM_KILLFOCUS)InvalidateRect(self->content,nullptr,FALSE);
        if(message==WM_PAINT&&(hwnd==self->entry||hwnd==self->finder)&&!GetWindowTextLengthW(hwnd)) {
            // The native cue disappears against a dark field, so draw the placeholder here.
            HDC dc=GetDC(hwnd);RECT r{};GetClientRect(hwnd,&r);r.left+=LOWORD(SendMessageW(hwnd,EM_GETMARGINS,0,0));
            ui::label(dc,hwnd==self->entry?L"Add a task":L"Find a tool, a setting or a task",r,self->normal,self->shell.silver);ReleaseDC(hwnd,dc);
        }
        if(message==WM_NCDESTROY)RemoveWindowSubclass(hwnd,entryProcedure,1);
        return result;
    }
    // Over glass the notch's background color is see-through, and Windows gives the pointer to the backdrop
    // behind it. The backdrop passes it on to the part there, so a button answers anywhere inside its frame.
    HWND passedTo=nullptr;
    bool passOn(UINT message,WPARAM w,LPARAM l,LRESULT& answer) {
        bool pointer=(message>=WM_MOUSEFIRST&&message<=WM_MOUSELAST&&message!=WM_MOUSEWHEEL&&message!=WM_MOUSEHWHEEL)||message==WM_SETCURSOR||message==WM_MOUSELEAVE;
        if(!pointer)return false;
        auto letGo=[&](HWND part){if(part&&IsWindow(part))SendMessageW(part,WM_MOUSELEAVE,0,0);};
        if(message==WM_MOUSELEAVE){HWND was=passedTo;passedTo=nullptr;letGo(was);return true;}
        if(!blurred||view==View::Closed||!IsWindowVisible(content)){if(passedTo){HWND was=passedTo;passedTo=nullptr;letGo(was);}return false;}
        POINT at{};
        if(message==WM_SETCURSOR)GetCursorPos(&at);else{at=POINT{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ClientToScreen(backdrop,&at);}
        HWND part=ui::partAt(content,at);
        if(!part)return false;
        if(message==WM_SETCURSOR){answer=SendMessageW(part,WM_SETCURSOR,reinterpret_cast<WPARAM>(part),MAKELPARAM(HTCLIENT,HIWORD(l)));return answer!=0;}
        if(message==WM_MOUSEMOVE) {
            if(part!=passedTo){HWND was=passedTo;passedTo=part;letGo(was);}
            TRACKMOUSEEVENT leave{sizeof(leave),TME_LEAVE,backdrop,0};TrackMouseEvent(&leave);
        }
        POINT inside=at;ScreenToClient(part,&inside);
        answer=SendMessageW(part,message,w,MAKELPARAM(inside.x,inside.y));
        return true;
    }
    static LRESULT CALLBACK backdropProcedure(HWND hwnd,UINT message,WPARAM w,LPARAM l) {
        if(message==WM_NCCREATE)SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        auto self=reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(message==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
        if(message==WM_SETCURSOR&&self&&self->backdrop==hwnd&&self->content)self->watchPointer();
        if(self&&self->backdrop==hwnd&&self->content) {LRESULT answer=0;if(self->passOn(message,w,l,answer))return answer;}
        if(message==WM_LBUTTONUP&&self&&self->view==View::Closed){PostMessageW(self->content,WM_COMMAND,MAKEWPARAM(Main,BN_CLICKED),0);return 0;}
        if(message==WM_RBUTTONUP&&self){POINT p{};GetCursorPos(&p);PostMessageW(self->content,WM_CONTEXTMENU,0,MAKELPARAM(p.x,p.y));return 0;}
        return DefWindowProcW(hwnd,message,w,l);
    }
    static LRESULT CALLBACK contentProcedure(HWND hwnd,UINT message,WPARAM w,LPARAM l) {
        if(message==WM_NCCREATE)SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        auto self=reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(!self||self->content!=hwnd)return DefWindowProcW(hwnd,message,w,l);
        try {return self->dispatch(message,w,l);}
        catch(const std::exception& error){try {self->fail(error);}catch(...){}return 0;}
    }
    LRESULT dispatch(UINT event,WPARAM w,LPARAM l) {
        switch(event) {
        case WM_PAINT: {
            PAINTSTRUCT state{};HDC target=BeginPaint(content,&state);RECT r{};GetClientRect(content,&r);
            HDC dc=CreateCompatibleDC(target);HBITMAP bitmap=CreateCompatibleBitmap(target,std::max(1L,r.right),std::max(1L,r.bottom));auto old=SelectObject(dc,bitmap);
            paint(dc);BitBlt(target,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);
            SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);EndPaint(content,&state);return 0;}
        case WM_ERASEBKGND:return 1;
        case WM_SETCURSOR:watchPointer();break; // the buttons pass it on too
        case WM_DRAWITEM:if(!parts.draw(*reinterpret_cast<DRAWITEMSTRUCT*>(l)))drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l));return TRUE;
        case DM_GETDEFID:return view==View::Search&&bestResult?MAKELONG(bestResult,DC_HASDEFID):0; // what Enter opens
        case WM_CTLCOLOREDIT: {
            HDC dc=reinterpret_cast<HDC>(w);SetTextColor(dc,shell.mist);SetBkColor(dc,shell.slate);return reinterpret_cast<LRESULT>(entryBrush);}
        case WM_CTLCOLORSTATIC: {
            HDC dc=reinterpret_cast<HDC>(w);SetTextColor(dc,shell.silver);SetBkColor(dc,shell.charcoal);return reinterpret_cast<LRESULT>(shellBrush);}
        case WM_COMMAND:
            if(LOWORD(w)==Entry&&HIWORD(w)==EN_CHANGE&&!refreshing){literal=false;duplicateChecked=false;SetTimer(content,Parse,130,nullptr);}
            else if(LOWORD(w)==Find){if(HIWORD(w)==EN_CHANGE&&!refreshing){find();arrange();}}
            else if(HIWORD(w)==BN_CLICKED&&(LOWORD(w)<Entry||LOWORD(w)>Entry))command(LOWORD(w));
            return 0;
        case WM_TIMER:
            if(w==RowDone)finishRow();else if(w==Parse)parse();
            else if(w==Feedback){KillTimer(content,Feedback);tick();}
            else if(w==Pointer)followPointer();
            else if(w==Tuck)checkTuck();
            else if(w==HoverLeave)checkHoverLeave();
            else if(w==Notice) {
                KillTimer(content,Notice);
                if(!message.empty()&&view!=View::Closed){message.clear();messageIsError=false;resizeForView(true);}
            }
            return 0;
        case WM_MOUSEWHEEL:
            wheel+=GET_WHEEL_DELTA_WPARAM(w);
            while(std::abs(wheel)>=WHEEL_DELTA) {
                int direction=wheel>0?-1:1;wheel+=direction*WHEEL_DELTA;
                if(view!=View::Search){scrollTasks(first+direction);continue;}
                POINT at{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(content,&at); // the column under the pointer
                int column=std::max(0,std::min(resultColumns-1,MulDiv(at.x,96,dpi)*resultColumns/std::max(1,targetWidth)));
                scrollResults(column,foundFirst[column]+direction);
            }
            return 0;
        case WM_VSCROLL:if(reinterpret_cast<HWND>(l)==item(ListTrack))scrollTasks(ui::Parts::scrolled(item(ListTrack),w));return 0;
        case ui::toolHeaderChanged:
            if(view==View::Tool&&reinterpret_cast<HWND>(l)==tool){describeHeader();arrange();}
            return 0;
        case ui::toolSayMessage:say(reinterpret_cast<const wchar_t*>(l),w!=0);return 0;
        case WM_MOUSEACTIVATE:if(GetForegroundWindow()!=content)prior=GetForegroundWindow();return MA_ACTIVATE;
        case WM_ACTIVATE:
            if(LOWORD(w)==WA_INACTIVE) {
                HWND focus=GetFocus();if(focus&&IsChild(content,focus))lastFocus=focus;
                if(!activating&&view!=View::Closed&&reinterpret_cast<HWND>(l)!=tooltip){
                    // An outside click leaves focus where the person clicked. The draft stays.
                    PostMessageW(content,WM_APP+1,0,0);
                }
            } else if(!HIWORD(w)&&view!=View::Closed) {
                // Coming back, the keyboard stays in the control that had it, as in a dialog,
                // rather than going to the notch itself.
                auto usable=[&](HWND c){return c&&IsChild(content,c)&&IsWindowVisible(c)&&IsWindowEnabled(c);};
                HWND focus=GetFocus();
                if(usable(focus))return 0;
                if(usable(lastFocus)){SetFocus(lastFocus);return 0;}
            }
            break;
        case WM_APP+1: {
            HWND front=GetForegroundWindow();
            // Menus, dialogs and file pickers opened from here belong to the visit.
            bool ours=front&&GetWindowThreadProcessId(front,nullptr)==GetCurrentThreadId();
            if(front!=content&&!ours&&!activating&&!pinned())collapse(false,true);
            return 0;}
        case ui::toolClosedMessage:
            if(view==View::Tool&&reinterpret_cast<HWND>(l)==tool&&!host.notchToolClosed(tool))leaveTool();
            return 0;
        case WM_CONTEXTMENU:
            if(reinterpret_cast<HWND>(w)==entry)break;
            contextMenu(reinterpret_cast<HWND>(w)==content?nullptr:reinterpret_cast<HWND>(w),l);return 0;
        case WM_DPICHANGED:rescale(HIWORD(w));return 0;
        case WM_DISPLAYCHANGE:reposition();return 0;
        case WM_SETTINGCHANGE:case WM_THEMECHANGED:
            {bool wasGlass=shell.glass;shell.update();if(shell.glass!=wasGlass)fonts();} // glass text needs other fonts
            brushes();parts.attach(content,shell.p,dpi);reposition();
            if(event==WM_SETTINGCHANGE)eachTool([&](HWND child){SendMessageW(child,event,w,l);});
            InvalidateRect(content,nullptr,TRUE);return 0;
        case WM_CLOSE:collapse(true);return 0;
        }
        return DefWindowProcW(content,event,w,l);
    }
    void rescale(int value) {
        if(value<=0||value==dpi)return;
        eachTool([&](HWND child) {
            RECT at{};GetWindowRect(child,&at);
            RECT next{0,0,MulDiv(at.right-at.left,value,dpi),MulDiv(at.bottom-at.top,value,dpi)};
            SendMessageW(child,0x02E0 /* WM_DPICHANGED */,MAKEWPARAM(value,value),reinterpret_cast<LPARAM>(&next));
        });
        dpi=value;fonts();parts.attach(content,shell.p,dpi);reposition();
    }
    void reposition() {
        anchor();
        if(view==View::Closed)resize(compactWidth(),compactHeight(),false);else resizeForView(false);
        checkCover();
    }
    // Other always-on-top windows, full-screen apps among them, can cover the notch. It goes back above them,
    // so it stays where the eye and the pointer expect it.
    static bool transient(HWND window) {
        wchar_t name[64]{};GetClassNameW(window,name,64);
        // Menus, tooltips and the taskbar's own flyouts come and go by themselves. The taskbar is never covered.
        for(const wchar_t* kind:{L"#32768",L"tooltips_class32",L"Shell_TrayWnd",L"Shell_SecondaryTrayWnd",L"Windows.UI.Core.CoreWindow",
            L"NotifyIconOverflowWindow",L"TopLevelWindowForOverflowXamlIsland",L"XamlExplorerHostIslandWindow",L"ForegroundStaging",L"SysShadow"})
            if(!std::wcscmp(name,kind))return true;
        return false;
    }
    void stayAbove() {
        if(!IsWindowVisible(content))return;
        // A game that owns the display draws over every window, and moving windows can disturb it.
        QUERY_USER_NOTIFICATION_STATE state{};
        if(SUCCEEDED(SHQueryUserNotificationState(&state))&&state==QUNS_RUNNING_D3D_FULL_SCREEN)return;
        RECT mine{},shape{};GetWindowRect(content,&mine);
        if(GetWindowRect(backdrop,&shape))UnionRect(&mine,&mine,&shape);
        for(HWND above=GetWindow(content,GW_HWNDPREV);above;above=GetWindow(above,GW_HWNDPREV)) {
            WindowAbove w;w.visible=IsWindowVisible(above)!=FALSE&&!IsIconic(above);
            DWORD process=0;GetWindowThreadProcessId(above,&process);w.ours=process==GetCurrentProcessId();
            if(!w.visible||w.ours)continue;
            DWORD cloaked=0;w.cloaked=SUCCEEDED(DwmGetWindowAttribute(above,14 /* DWMWA_CLOAKED */,&cloaked,sizeof(cloaked)))&&cloaked;
            w.clickThrough=(GetWindowLongPtrW(above,GWL_EXSTYLE)&WS_EX_TRANSPARENT)!=0;
            w.transient=transient(above);RECT r{};GetWindowRect(above,&r);w.bounds={r.left,r.top,r.right,r.bottom};
            if(!coversNotch(w,{mine.left,mine.top,mine.right,mine.bottom}))continue;
            for(HWND part:{backdrop,content})SetWindowPos(part,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
            return;
        }
    }
    // While closed, the notch moves to the top of the screen where the app in use is.
    void followScreen() {
        if(view!=View::Closed||animating()||!host.notchFollowsScreen())return;
        HWND front=GetForegroundWindow();
        if(!front||front==content||front==backdrop||!IsWindowVisible(front)||IsIconic(front))return;
        DWORD process=0;GetWindowThreadProcessId(front,&process);
        if(process==GetCurrentProcessId()||transient(front))return;
        wchar_t name[64]{};GetClassNameW(front,name,64);
        if(!std::wcscmp(name,L"WorkerW")||!std::wcscmp(name,L"Progman"))return; // the desktop spans every screen
        HMONITOR next=MonitorFromWindow(front,MONITOR_DEFAULTTONULL);
        if(!next||next==monitor)return;
        monitor=next;reposition();
    }
    // The closed notch stays on top, so Ctrl lets the pointer reach the tabs and buttons under it.
    bool pointerOver() const {
        POINT p{};
        if(!GetCursorPos(&p))return false;
        int half=px(width)/2+px(shoulder());
        return p.x>=anchorX-half&&p.x<anchorX+half&&p.y>=anchorY&&p.y<anchorY+px(height);
    }
    // Windows reports the pointer only while the notch can be clicked, so a timer follows it until it leaves.
    void watchPointer() {
        if(watching||view!=View::Closed||!shown())return;
        GetAsyncKeyState(VK_CONTROL); // forget a press from before the pointer arrived
        watching=SetTimer(content,Pointer,40,nullptr)!=0;
    }
    void followPointer() {
        bool over=view==View::Closed&&shown()&&pointerOver();
        // The low bit catches a tap that ended between two checks.
        bool pressed=(GetAsyncKeyState(VK_CONTROL)&0x8001)!=0;
        setSeeThrough(peek.update(over,pressed));
        if(!over){hoverSince=0;stopWatching();return;}
        // "Open on hover": a pointer that rests on the closed notch opens it. Ctrl, a held button or a drop does not.
        if(!host.notchOpensOnHover()||pressed||dropHover||(GetAsyncKeyState(VK_LBUTTON)&0x8000)){hoverSince=0;return;}
        auto now=GetTickCount64();
        if(!hoverSince)hoverSince=now;
        else if(now-hoverSince>=hoverDelay) {
            hoverSince=0;stopWatching();
            openCompact();
            if(view!=View::Closed){hoverOpened=true;hoverAway=0;SetTimer(content,HoverLeave,80,nullptr);}
        }
    }
    // A notch opened by hovering closes a moment after the pointer leaves, unless it was used: clicked, or typed in.
    void checkHoverLeave() {
        if(!hoverOpened||view==View::Closed){endHover();return;}
        POINT p{};GetCursorPos(&p);
        RECT r{};GetWindowRect(content,&r);InflateRect(&r,px(12),px(12));
        bool inside=PtInRect(&r,p)!=FALSE;
        if((inside&&(GetAsyncKeyState(VK_LBUTTON)&0x8001))||GetWindowTextLengthW(entry)>0){endHover();return;} // in use: it stays, as after a click
        if(inside){hoverAway=0;return;}
        auto now=GetTickCount64();
        if(!hoverAway)hoverAway=now;
        else if(now-hoverAway>=hoverLeaveDelay){endHover();collapse(true);}
    }
    void endBirdDrag(HWND button,bool drop) {
        if(!birdPress)return;
        bool dragged=birdDragging;
        birdPress=birdDragging=false; // before letting go of the pointer, which reports a change of capture
        birdDrag.end();
        if(GetCapture()==button)ReleaseCapture();
        InvalidateRect(button,nullptr,FALSE);
        if(!drop)return;
        if(!dragged){PostMessageW(content,WM_COMMAND,MAKEWPARAM(Main,BN_CLICKED),reinterpret_cast<LPARAM>(button));return;}
        POINT at{};GetCursorPos(&at);
        MONITORINFO info{};info.cbSize=sizeof(info);
        if(GetMonitorInfoW(MonitorFromPoint(at,MONITOR_DEFAULTTONEAREST),&info)&&birdLanding(at.y,info.rcMonitor.top,info.rcMonitor.bottom)==birdToDock)
            host.notchRun(birdToDock,POINT{});
    }
    void endHover() {
        if(hoverOpened)KillTimer(content,HoverLeave);
        hoverOpened=false;hoverAway=0;
    }
    void stopWatching() {
        if(watching){KillTimer(content,Pointer);watching=false;}
        setSeeThrough(peek.update(false,false));
    }
    void setSeeThrough(bool on) {
        if(on==seeThrough)return;
        seeThrough=on;
        for(HWND part:{content,backdrop}) {
            auto style=GetWindowLongPtrW(part,GWL_EXSTYLE);
            SetWindowLongPtrW(part,GWL_EXSTYLE,on?style|WS_EX_TRANSPARENT:style&~static_cast<LONG_PTR>(WS_EX_TRANSPARENT));
        }
        if(on)SendMessageW(tooltip,TTM_POP,0,0);
        applyAlpha();
        if(shown())drawBackdrop();
    }
    // Hide behind windows -------------------------------------------------------------------
    // While a window covers the closed notch, it steps aside. A thin strip along the top edge, as wide as the closed
    // notch, brings it back when the pointer rests there. Window events say when to look again, so nothing polls.
    bool stepsAside() const {return content&&on&&host.notchStepsAside();}
    bool tucked() const {return on&&!temporary&&view==View::Closed&&!dropHover&&tuck.away();}
    RECT closedArea() const { // where the closed notch is, or would be
        int w=view==View::Closed?targetWidth:compactWidth(),h=view==View::Closed?targetHeight:compactHeight();
        int half=px(w)/2+px(11);
        return {anchorX-half,anchorY,anchorX+half,anchorY+px(h)};
    }
    CoverCandidate describe(HWND window) const {
        CoverCandidate c;
        if(!window||!IsWindow(window)||!IsWindowVisible(window)||IsIconic(window)||transient(window))return c;
        DWORD process=0;GetWindowThreadProcessId(window,&process);
        if(process==GetCurrentProcessId())return c;
        wchar_t name[64]{};GetClassNameW(window,name,64);
        if(!std::wcscmp(name,L"WorkerW")||!std::wcscmp(name,L"Progman"))return c; // the desktop
        if(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TRANSPARENT)return c;      // clicks go through it anyway
        DWORD cloaked=0;
        if(SUCCEEDED(DwmGetWindowAttribute(window,DWMWA_CLOAKED,&cloaked,sizeof(cloaked)))&&cloaked)return c; // on another desktop
        // The frame that shows, without the invisible edges used for resizing.
        RECT r{};
        if(FAILED(DwmGetWindowAttribute(window,DWMWA_EXTENDED_FRAME_BOUNDS,&r,sizeof(r)))&&!GetWindowRect(window,&r))return c;
        c.usable=true;c.sameScreen=MonitorFromWindow(window,MONITOR_DEFAULTTONULL)==monitor;
        c.left=r.left;c.top=r.top;c.right=r.right;c.bottom=r.bottom;
        return c;
    }
    static Impl*& hooked() {static Impl* owner=nullptr;return owner;}
    static void CALLBACK coverEvent(HWINEVENTHOOK,DWORD event,HWND window,LONG object,LONG child,DWORD,DWORD) {
        Impl* self=hooked();
        if(!self)return;
        if(event>=EVENT_OBJECT_DESTROY) { // object events count only for the window that covers, or the one in use as it moves
            if(object!=OBJID_WINDOW||child!=CHILDID_SELF||!window)return;
            if(window!=self->cover&&(event!=EVENT_OBJECT_LOCATIONCHANGE||window!=GetForegroundWindow()))return;
        }
        try {self->checkCover();}catch(...){}
    }
    void hookCovers(bool want) {
        if(want==!coverHooks.empty())return;
        if(!want) {
            for(auto hook:coverHooks)UnhookWinEvent(hook);
            coverHooks.clear();
            if(hooked()==this)hooked()=nullptr;
            return;
        }
        hooked()=this;
        const DWORD ranges[][2]={{EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND},{EVENT_SYSTEM_MOVESIZEEND,EVENT_SYSTEM_MOVESIZEEND},
            {EVENT_SYSTEM_MINIMIZESTART,EVENT_SYSTEM_MINIMIZEEND},{EVENT_OBJECT_DESTROY,EVENT_OBJECT_HIDE},
            {EVENT_OBJECT_LOCATIONCHANGE,EVENT_OBJECT_LOCATIONCHANGE},{EVENT_OBJECT_CLOAKED,EVENT_OBJECT_UNCLOAKED}};
        for(auto& range:ranges)
            if(auto hook=SetWinEventHook(range[0],range[1],nullptr,coverEvent,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS))coverHooks.push_back(hook);
    }
    void checkCover() {
        bool want=stepsAside();
        hookCovers(want);
        tuck.setEnabled(want);
        HWND next=nullptr;
        if(want) {
            RECT a=closedArea();HWND front=GetForegroundWindow();
            next=reinterpret_cast<HWND>(chooseCover(reinterpret_cast<std::uintptr_t>(front),describe(front),reinterpret_cast<std::uintptr_t>(cover),describe(cover),
                a.left,a.top,a.right,a.bottom));
        }
        cover=next;
        tuck.setCovered(next!=nullptr);
        checkTuck();
    }
    void checkTuck() {
        if(!content)return;
        auto now=GetTickCount64();
        POINT p{};GetCursorPos(&p);
        bool onStrip=!stripPress&&strip&&IsWindowVisible(strip)&&PtInRect(&stripAt,p);
        bool inUse=view!=View::Closed||dropHover||temporary||(IsWindowVisible(content)&&pointerOver());
        tuck.update(onStrip,inUse,now);
        if(tucked()!=wasTucked)apply(); // also after a cover came or went, or the setting changed
        syncStrip(now);
    }
    void syncStrip(std::uint64_t now) {
        bool want=on&&!temporary&&view==View::Closed&&tuck.stripShown(now);
        MONITORINFO info{};info.cbSize=sizeof(info);
        if(want&&(strip||createStrip())&&GetMonitorInfoW(monitor,&info)) {
            RECT a=closedArea();
            // On the top edge, where a pointer pushed up stops. Below a taskbar at the top, the strip is under it.
            RECT at{a.left,info.rcWork.top,a.right,info.rcWork.top+std::max(2,px(2))};
            if(!EqualRect(&at,&stripAt)||!IsWindowVisible(strip)) {
                stripAt=at;
                SetWindowPos(strip,HWND_TOPMOST,at.left,at.top,at.right-at.left,at.bottom-at.top,SWP_NOACTIVATE|SWP_SHOWWINDOW);
            }
        } else if(strip&&IsWindowVisible(strip))ShowWindow(strip,SW_HIDE);
        bool wait=view==View::Closed&&tuck.waiting(now); // an open notch stays; closing it looks again
        if(wait&&!tuckTimer)tuckTimer=SetTimer(content,Tuck,40,nullptr)!=0;
        else if(!wait&&tuckTimer){KillTimer(content,Tuck);tuckTimer=false;}
    }
    bool createStrip() {
        auto instance=GetModuleHandleW(nullptr);
        WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.hInstance=instance;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
        wc.hbrBackground=static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));wc.lpfnWndProc=edgeProcedure;wc.lpszClassName=edgeClass;
        if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
        strip=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED,edgeClass,L"",WS_POPUP,0,0,1,1,nullptr,nullptr,instance,this);
        if(!strip)return false;
        SetLayeredWindowAttributes(strip,0,1,LWA_ALPHA); // unseen, yet it still feels the pointer
        if(dropTarget)RegisterDragDrop(strip,dropTarget);  // a file dragged to the edge brings the notch back
        return true;
    }
    static LRESULT CALLBACK edgeProcedure(HWND hwnd,UINT message,WPARAM w,LPARAM l) {
        if(message==WM_NCCREATE)SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        auto self=reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(self&&self->strip==hwnd) {
            try {
                switch(message) {
                case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
                case WM_MOUSEMOVE:
                    if(!(w&(MK_LBUTTON|MK_RBUTTON|MK_MBUTTON)))self->stripPress=0; // a release that went elsewhere
                    self->checkTuck();return 0;
                // Windows sends the rest of a press to the window it began on, so the strip keeps the press
                // and hands the whole click on when the button comes up.
                case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:case WM_MBUTTONDOWN:self->stripPress=message;return 0;
                case WM_LBUTTONUP:case WM_RBUTTONUP:case WM_MBUTTONUP:
                    if(self->stripPress==message-1){self->stripPress=0;self->passClick(message-1);}
                    return 0;
                }
            } catch(...) {}
        }
        return DefWindowProcW(hwnd,message,w,l);
    }
    // The strip never keeps a click, which was meant for a tab or a title bar: it steps away and Windows
    // clicks the same button again on what is underneath. A second click soon after goes there by itself.
    void passClick(UINT down) {
        bool left=down==WM_LBUTTONDOWN,right=down==WM_RBUTTONDOWN;
        if(GetSystemMetrics(SM_SWAPBUTTON))std::swap(left,right); // sent input is swapped again, as a real press is
        DWORD flag=left?MOUSEEVENTF_LEFTDOWN:right?MOUSEEVENTF_RIGHTDOWN:MOUSEEVENTF_MIDDLEDOWN;
        ShowWindow(strip,SW_HIDE);
        auto now=GetTickCount64();tuck.passedClick(now);
        // Where the pointer is now, which is where it was released unless it moved on at once.
        INPUT input[2]{};
        for(auto& one:input)one.type=INPUT_MOUSE;
        input[0].mi.dwFlags=flag;input[1].mi.dwFlags=flag<<1; // each button's release is the flag after its press
        SendInput(2,input,sizeof(INPUT));
        syncStrip(now);
    }
    void tick() {
        if(!content||!(on||temporary))return;
        stayAbove();followScreen();
        auto before=compact;auto shown=shortcuts;bool urgent=powerUrgent;int hadPrivacy=privacy,hadBird=bird;
        bool hadMedia=media,wasPlaying=mediaPlaying,couldGoBack=canPrevious,couldSkip=canNext;auto shownMedia=mediaView;
        loadActivity();checkCover(); // also catches a change no window event reported
        if(compact.activity==NotchActivity::Done)SetTimer(content,Feedback,300,nullptr);
        if(view==View::Closed) {
            if((animating()&&leaving)||(compact==before&&privacy==hadPrivacy&&bird==hadBird))return;
            int w=compactWidth(),h=compactHeight();
            if(w!=targetWidth||h!=targetHeight)resize(w,h,true);
            else if(compact.activity!=before.activity||compact.label!=before.label||couldGoBack!=canPrevious||couldSkip!=canNext||wasPlaying!=mediaPlaying)arrange();
            InvalidateRect(item(Main),nullptr,FALSE);
            if(currentProgress()>=0||before.progress>=0)drawBackdropIfIdle();
        } else if(isOpen()) {
            if(powerUrgent&&!urgent)say(warning(),true); // the last minute before the computer turns off
            if(view==View::Categories&&!animating()){features=host.notchFeatures();describeTiles();}
            if(homeView()&&!animating()) {
                bool same=shown.size()==shortcuts.size()&&hadMedia==media&&urgent==powerUrgent&&wasPlaying==mediaPlaying&&couldGoBack==canPrevious&&couldSkip==canNext&&shownMedia.label==mediaView.label;
                for(std::size_t i=0;same&&i<shown.size();++i)same=shown[i].idle==shortcuts[i].idle&&shown[i].view.activity==shortcuts[i].view.activity&&shown[i].view.label==shortcuts[i].view.label;
                if(!same)arrange();else for(int i=0;i<maxShortcuts;++i)InvalidateRect(item(Activity+i),nullptr,FALSE);
            }
        }
    }
    void drawBackdropIfIdle(){if(!animating())drawBackdrop();}
    void drawLogo() {
        if(!content||!shown()||animating()||!IsWindowVisible(content))return;
        if(view==View::Closed){if(compact.activity==NotchActivity::Idle)InvalidateRect(item(Main),nullptr,FALSE);return;}
        if(view==View::Tool||view==View::Search)return; // tools show no logo
        int left=ui::compact::inset,top=frame().headerY+5,size=26;
        RECT mark{px(left)-1,px(top)-1,px(left+size)+1,px(top+size)+1};InvalidateRect(content,&mark,FALSE);
    }
    void refresh() {
        if(!content||!(on||temporary))return;
        loadActivity();checkCover();
        if(justCompleted)return; // finishRow reloads after its short feedback.
        load();
        if(view==View::Tasks){resizeForView(true);}
        else if(view==View::Closed)tickClosed();
        else if(view==View::Categories&&!animating()){features=host.notchFeatures();describeTiles();}
        else if(view==View::Search&&!animating()){find(false);arrange();}
    }
    void tickClosed() {
        int w=compactWidth(),h=compactHeight();
        if(w!=targetWidth||h!=targetHeight)resize(w,h,true);else if(!animating()){arrange();drawBackdrop();}
    }
};

NotchWindow::NotchWindow(NotchHost& host):impl_(new Impl(host)){}
NotchWindow::~NotchWindow()=default;
void NotchWindow::enable(bool on,HWND reference) {
    auto& self=*impl_;
    if(on==self.on&&(on?self.content!=nullptr:!self.temporary))return;
    if(on) {
        self.anchor(reference);self.create();self.anchor(reference);
        self.on=true;self.load();self.loadActivity();
        if(self.view==View::Closed)self.resize(self.compactWidth(),self.compactHeight(),false);
        self.checkCover();
    } else {
        if(self.view!=View::Closed)self.collapse(false);
        self.on=false;self.temporary=false;self.apply();self.checkCover();
    }
}
bool NotchWindow::enabled() const {return impl_->on;}
bool NotchWindow::open() const {return impl_->view!=View::Closed;}
void NotchWindow::refresh(){impl_->refresh();}
void NotchWindow::tick(){impl_->tick();}
void NotchWindow::drawLogo(){impl_->drawLogo();}
void NotchWindow::capture(HWND reference) {
    auto& self=*impl_;
    self.summon(reference);
    HWND before=GetForegroundWindow();
    self.returnAfterSave=before!=self.content;
    self.openTasks(true);
    if(before!=self.content)self.prior=before;
}
void NotchWindow::showSearch(HWND reference) {impl_->summon(reference);impl_->openSearch();}
void NotchWindow::showList(Filter filter,HWND reference) {
    impl_->summon(reference);impl_->openList(filter);
}
void NotchWindow::showTasks(HWND reference) {impl_->summon(reference);if(!impl_->host.notchResume())impl_->openTasks(false);}
HWND NotchWindow::prepare(HWND reference) {impl_->summon(reference);return impl_->content;}
void NotchWindow::showTool(HWND tool,HWND focus,int feature,bool keepOpen) {impl_->openTool(tool,focus,feature,keepOpen);}
bool NotchWindow::showing(HWND tool) const {return tool&&impl_->view==View::Tool&&impl_->tool==tool;}
void NotchWindow::say(const std::wstring& text,bool error) {impl_->say(text,error);}
void NotchWindow::collapse(bool returnFocus){impl_->collapse(returnFocus);}
HWND NotchWindow::handle() const {return impl_->content;}
bool NotchWindow::translate(MSG& message) {
    auto& self=*impl_;
    if(!self.content||(message.hwnd!=self.content&&!IsChild(self.content,message.hwnd)))return false;
    if(message.message==WM_KEYDOWN&&!ui::droppedDown(GetFocus())) {
        try {
            HWND focus=GetFocus();bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
            if(message.wParam==VK_ESCAPE) {
                // Clear the search, then go back, then to the tasks, then collapse.
                if(self.view==View::Search) {
                    if(GetWindowTextLengthW(self.finder)){SetWindowTextW(self.finder,L"");SetFocus(self.finder);}else self.command(Back);
                    return true;
                }
                if(self.view==View::Categories){self.command(ShowTasks);return true;}
                if(self.view==View::Tool){self.command(Back);return true;}
                if(self.duplicate){self.duplicate=0;self.parse();SetFocus(self.entry);}
                else self.command(Close);
                return true;
            }
            if(message.wParam==VK_RETURN) {
                if(focus==self.entry){if(self.composing())return false;if(ctrl){self.parse();self.details();}else self.command(EntryAdd);return true;}
                if(focus==self.finder){if(self.bestResult)self.command(self.bestResult);return true;}
                wchar_t kind[20]{};if(focus)GetClassNameW(focus,kind,20);
                if(!_wcsicmp(kind,L"Button")){SendMessageW(focus,BM_CLICK,0,0);return true;}
            }
            if(ctrl&&message.wParam=='Z'&&focus!=self.entry&&self.view==View::Tasks) {
                if(self.host.notchCanUndo())self.command(Undo);
                return true;
            }
            if(ctrl&&message.wParam=='A'&&(focus==self.entry||focus==self.finder)){SendMessageW(focus,EM_SETSEL,0,-1);return true;}
            if(ctrl&&message.wParam=='K'&&self.view!=View::Closed){self.openSearch();return true;}
            if(self.view==View::Tasks&&(message.wParam==VK_NEXT||message.wParam==VK_PRIOR)){self.scrollTasks(self.first+(message.wParam==VK_NEXT?maxRows:-maxRows));return true;}
            if(self.view==View::Tasks&&focus&&!self.justCompleted) {
                int id=GetDlgCtrlID(focus),column=0,row=-1;
                for(int base:{int(Check),int(Title),int(Star)})if(id>=base&&id<base+maxRows&&id-base<self.visibleRows()){column=base;row=id-base;}
                if(focus==self.entry&&message.wParam==VK_DOWN&&self.visibleRows()){SetFocus(self.item(Title));return true;}
                if(row>=0) {
                    TaskId task=self.rows[row].id;
                    switch(message.wParam) {
                    case VK_DELETE:
                        self.host.notchDelete(task);self.load();self.loadActivity();self.resizeForView(true);
                        row=std::min(row,self.visibleRows()-1);SetFocus(row>=0?self.item(column+row):self.entry);return true;
                    case VK_F2:self.host.notchOpenTask(task);return true;
                    case 'S':if(!ctrl)break;self.command(Star+row);return true;
                    case VK_DOWN:
                        if(row+1<self.visibleRows())SetFocus(self.item(column+row+1));
                        else self.scrollTasks(self.first+1); // the list moves under the keyboard
                        return true;
                    case VK_UP:
                        if(row)SetFocus(self.item(column+row-1));
                        else if(self.first)self.scrollTasks(self.first-1);
                        else SetFocus(self.entry);
                        return true;
                    }
                }
            }
            if(self.isOpen()&&self.arrow(message.wParam,focus))return true;
        } catch(const std::exception& error){self.fail(error);return true;}
    }
    return IsDialogMessageW(self.content,&message)!=FALSE;
}
}

// SPDX-License-Identifier: MIT
#include "../pdf/document.hpp"
#include "../printing/print.hpp"
#include <commdlg.h>
#include <shellapi.h>
#include <commctrl.h>
#include "prompt.hpp"
#include "../search/text.hpp"
#include "../cache/tiles.hpp"
#include "../settings/preferences.hpp"
#include "../rendering/worker.hpp"
#include "../rendering/composition.hpp"
#include <dwmapi.h>
#include <array>
#include <windowsx.h>
#include <cmath>
#include "../ui/sidebar.hpp"
#include "../ui/links.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include <type_traits>

namespace {
struct Tab {
    std::wstring name;
    std::unique_ptr<vayu::Document> document;
    int page = 0;
    double zoom = 1;
    vayu::Bounds bounds{};
    vayu::Span selection{};
    int anchor=-1,origin=0,scanned=0,searchStart=0;
    unsigned queryGeneration=0,pendingGeneration=0;
    int scroll=0,pan=0,rotation=0;
    bool continuous=true,facing=false;
    int sizing=0;
    struct Visible {int page=-1; vayu::Bounds box{};};
    std::vector<Visible> visible;
    std::wstring query;
    std::vector<vayu::Span> matches;
    size_t matchIndex=0;
    bool exact=false;
    std::unique_ptr<vayu::Worker> worker;
    std::filesystem::path source;
    bool restarted=false,encrypted=false,includeInHistory=true;
    ULONGLONG scrollingUntil=0;int direction=1;
    double displayedZoom=1;
};
std::vector<Tab> tabs;
size_t active = 0;
vayu::Sidebar sidebar;
HWND strip{}; HMENU history{};
vayu::TileCache cache,previews;
size_t cacheChoice=0;
int performanceMode=0,docColour=0,defaultLayout=0,defaultSizing=0,theme=0;
bool accelerated=true;
vayu::Composition composition;
bool dark() {
    if(theme!=0)return theme==2;
    DWORD light=1,bytes=sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&bytes);
    return light==0;
}
void themeWindow(HWND hwnd) {BOOL useDark=dark();DwmSetWindowAttribute(hwnd,20,&useDark,sizeof(useDark));}
std::unique_ptr<vayu::Preferences> prefs;
bool restoreSession=false,rememberPosition=true;
std::vector<std::pair<std::filesystem::path,int>> recent;
void recordPosition(const Tab& tab) {
    if(!tab.includeInHistory) return;
    auto i=std::find_if(recent.begin(),recent.end(),[&](const auto& e){return e.first==tab.source;});
    if(i!=recent.end()) recent.erase(i);
    recent.insert(recent.begin(),{tab.source,rememberPosition?tab.page:0});
    if(recent.size()>20) recent.resize(20);
}
void saveSettings() {
    for(auto& t:tabs) recordPosition(t);
    if(!prefs || !prefs->start()) return;
    bool ok=true;
    auto put=[&](const wchar_t* section,const wchar_t* key,const std::wstring& value){if(!prefs->put(section,key,value))ok=false;};
    put(L"Reader",L"Theme",std::to_wstring(theme));put(L"Reader",L"Hardware",std::to_wstring(accelerated));
    put(L"Reader",L"Colour",std::to_wstring(docColour));
    put(L"Reader",L"Layout",std::to_wstring(defaultLayout));
    put(L"Reader",L"Sizing",std::to_wstring(defaultSizing));
    put(L"Reader",L"Performance",std::to_wstring(performanceMode));
    put(L"Reader",L"Cache",std::to_wstring(cacheChoice));put(L"Reader",L"Restore",std::to_wstring(restoreSession));
    put(L"Reader",L"Position",std::to_wstring(rememberPosition));
    for(size_t i=0;i<recent.size();++i) {
        auto key=std::to_wstring(i);put(L"Recent",key.c_str(),recent[i].first.wstring());
        put(L"Page",key.c_str(),std::to_wstring(rememberPosition?recent[i].second:0));
    }
    if(restoreSession) for(size_t i=0;i<std::min<size_t>(tabs.size(),64);++i)
        put(L"Session",std::to_wstring(i).c_str(),tabs[i].source.wstring());
    prefs->finish(ok);
}
constexpr std::array<unsigned,7> cacheMiB={0,32,64,128,256,512,1024};
void budget() { MEMORYSTATUSEX m{sizeof(m)}; GlobalMemoryStatusEx(&m);
    auto available=static_cast<size_t>(m.ullAvailPhys); size_t desired=cacheChoice ? size_t(cacheMiB[cacheChoice])<<20 : std::clamp(available/(performanceMode==1?64:performanceMode==2?10:20),size_t(32)<<20,size_t(256)<<20);
    auto total=std::min(desired,std::max(size_t(4)<<20,available/4));
    cache.limit(total-total/8);sidebar.thumbnailLimit(total/16);previews.limit(total/16);
}
int tabHeight=58;
HWND toolbar{},pageEntry{},status{};
bool resizingSidebar=false;
enum Command { Open = 1, Close, NextTab, Previous, Next, Smaller, Larger, Fit, Print, Jump, First, Last, PrevTab, Find, NextHit, PrevHit, Copy, SelectText, Case, Continuous, Facing, Rotate, CustomZoom, Fullscreen, Restore, Remember, ClearHistory, SidebarView, FitWidth, Actual, Properties, Defaults, NormalColour, Sepia, Invert, Balanced, LowMemory, Performance, AutomaticTheme, LightTheme, DarkTheme, Hardware };
void refresh(HWND window) {
    RemovePropW(window,L"VayuPDF.ViewportReady");
    std::wstring title = L"VayuPDF";
    if (!tabs.empty()) {
        const auto& t = tabs[active];
        title = t.name + L"  •  " + std::to_wstring(t.page + 1) + L" / " +
            std::to_wstring(t.document->pages()) + L"  —  VayuPDF";
    }
    sidebar.document(tabs.empty()?nullptr:tabs[active].document.get(),tabs.empty()?0:tabs[active].page);
    TabCtrl_SetCurSel(strip,static_cast<int>(active));
    if(!tabs.empty() && tabs[active].worker && tabs[active].worker->searching()) SetTimer(window,1,15,nullptr);
    if(!tabs.empty() && !tabs[active].query.empty()) {
        const auto& t=tabs[active];
        title+=L"  |  "+std::to_wstring(t.matches.size())+L" matches — "+std::to_wstring(t.scanned)+L" pages searched";
        if(t.matches.size()>=100000) title+=L" (result limit)";
        else if(t.scanned<t.document->pages()) SetTimer(window,1,10,nullptr);
    }
    if(!tabs.empty()) {
        auto& t=tabs[active];auto statusText=L"Page "+std::to_wstring(t.page+1)+L" / "+std::to_wstring(t.document->pages());
        SendMessageW(status,SB_SETTEXTW,0,(LPARAM)statusText.c_str());SetWindowTextW(pageEntry,std::to_wstring(t.page+1).c_str());
    } else {SendMessageW(status,SB_SETTEXTW,0,(LPARAM)L"Ready");SetWindowTextW(pageEntry,L"");}
    SetWindowTextW(window, title.c_str());
    InvalidateRect(window, nullptr, TRUE);
}
void open(HWND window, const std::filesystem::path& path) {
    try {
        std::unique_ptr<vayu::Document> doc;
        bool protectedFile=false;std::unique_ptr<vayu::Worker> unlockedWorker;
        try { doc=std::make_unique<vayu::Document>(path); }
        catch(const vayu::PasswordRequired&) {
            protectedFile=true;
            while(!doc) {
                vayu::Prompt password{L"Enter document password",{}};
                if(!vayu::prompt(window,password,true)) return;
                int n=WideCharToMultiByte(CP_UTF8,0,password.value.c_str(),-1,nullptr,0,nullptr,nullptr);
                std::vector<char> utf8(n);
                WideCharToMultiByte(CP_UTF8,0,password.value.c_str(),-1,utf8.data(),n,nullptr,nullptr);
                SecureZeroMemory(password.value.data(),password.value.size()*sizeof(wchar_t));
                try { doc=std::make_unique<vayu::Document>(path,utf8.data()); unlockedWorker=std::make_unique<vayu::Worker>(path,utf8.data()); }
                catch(const vayu::PasswordRequired&) { MessageBoxW(window,L"Incorrect password.",L"VayuPDF",MB_ICONWARNING); }
                SecureZeroMemory(utf8.data(),utf8.size());
            }
        }
        if (!doc->pages()) throw std::runtime_error("The document has no pages.");
        tabs.emplace_back();tabs.back().name=path.filename().wstring();tabs.back().document=std::move(doc);
        active = tabs.size() - 1;
        tabs.back().source=path;tabs.back().continuous=defaultLayout!=1;tabs.back().facing=defaultLayout==2;tabs.back().sizing=defaultSizing;
        if(rememberPosition) for(auto& entry:recent) if(entry.first==path)
            tabs.back().page=std::clamp(entry.second,0,tabs.back().document->pages()-1);
        recordPosition(tabs.back());
        tabs.back().encrypted=protectedFile;
        tabs.back().worker=protectedFile?std::move(unlockedWorker):std::make_unique<vayu::Worker>(path);
        TCITEMW item{}; item.mask=TCIF_TEXT; item.pszText=tabs.back().name.data();
        TabCtrl_InsertItem(strip,static_cast<int>(active),&item);
        refresh(window);
    } catch (const std::exception& e) { MessageBoxA(window, e.what(), "Open PDF", MB_ICONERROR); }
}
void printSeparately(HWND owner,const std::filesystem::path& path) {
    std::vector<wchar_t> exe(32768);
    if(!GetModuleFileNameW(nullptr,exe.data(),static_cast<DWORD>(exe.size())))return;
    std::wstring params=L"--print-file \""+path.wstring()+L"\"";
    SHELLEXECUTEINFOW launch{sizeof(launch)};launch.hwnd=owner;launch.lpFile=exe.data();
    launch.lpParameters=params.c_str();launch.nShow=SW_SHOWNORMAL;launch.fMask=SEE_MASK_NOASYNC;
    if(!ShellExecuteExW(&launch))MessageBoxW(owner,L"Could not start the print dialog.",L"VayuPDF",MB_ICONERROR);
}
void paint(HWND window, HDC dc) {
    RECT r{};
    GetClientRect(window, &r);
    if (tabs.empty()) {
        DrawTextW(dc,L"Open a PDF with Ctrl+O, or drop one here.",-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        return;
    }
    auto& tab = tabs[active];
    int left=sidebar.inset();
    int w = r.right-left, h = r.bottom-tabHeight-22;
    if (w <= 0 || h <= 0) return;
    int row=std::max(1,static_cast<int>(h*std::max(1.,tab.zoom)));
    int columns=tab.facing?2:1;int columnWidth=std::max(1,w/columns);
    int offset=std::max(0,tab.scroll);
    tab.visible.clear();
    RECT background{left,tabHeight,left+w,tabHeight+h};
    HBRUSH canvas=CreateSolidBrush(dark()?RGB(52,52,54):RGB(212,212,214));
    FillRect(dc,&background,canvas);DeleteObject(canvas);
    budget();
    if(tab.worker && !tab.worker->live()) {
        if(!tab.restarted && !tab.encrypted) {tab.restarted=true;tab.worker=std::make_unique<vayu::Worker>(tab.source);}
        if(!tab.worker->live()) {
            DrawTextW(dc,L"Rendering worker stopped. Reopen the document to retry.",-1,&background,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            return;
        }
    }
    bool missingTile=false;
    bool rapid=GetTickCount64()<tab.scrollingUntil;
    int firstPage=tab.page-tab.page%columns;
    for(int pageNo=firstPage,top=tabHeight-offset;top<tabHeight+h && pageNo<tab.document->pages();
        ++pageNo,top+=(pageNo%columns==0?row:0)) {
        using Page=std::unique_ptr<std::remove_pointer_t<FPDF_PAGE>,decltype(&FPDF_ClosePage)>;
        Page page(nullptr,FPDF_ClosePage);
        FS_SIZEF size{};
        if(!FPDF_GetPageSizeByIndexF(tab.document->get(),pageNo,&size)) continue;
        double pw=size.width,ph=size.height;
        if(tab.rotation%2) std::swap(pw,ph);
        if(!(pw>0 && ph>0 && std::isfinite(pw) && std::isfinite(ph))) continue;
        double fit=std::min(columnWidth/pw,h/ph);
        double nominal=tab.sizing==1?columnWidth/pw:(tab.sizing==2?GetDpiForWindow(window)/72.:fit);
        double scale=std::min(nominal*tab.zoom,1000000./std::max(pw,ph));
        if(pageNo==tab.page) tab.displayedZoom=scale*72/GetDpiForWindow(window);
        int width=std::max(1,static_cast<int>(pw*scale)),height=std::max(1,static_cast<int>(ph*scale));
        if(!tab.facing) row=std::max(h,height);
        int x=left+(pageNo%columns)*columnWidth+(columnWidth-width)/2+
            std::clamp(tab.pan,-std::max(0,(width-columnWidth)/2),std::max(0,(width-columnWidth)/2));
        int y=top+(row-height)/2;
        vayu::Bounds box{x,y,width,height,tab.rotation};tab.visible.push_back({pageNo,box});
        constexpr int side=256;
        auto previewSize=[](int width,int height) {double scale=std::min(1.,128./std::max(width,height));
            return std::pair{std::max(1,int(width*scale)),std::max(1,int(height*scale))};};
        auto [pwSmall,phSmall]=previewSize(width,height);
        vayu::TileKey previewKey{tab.document.get(),pageNo,pwSmall,phSmall,0,0,tab.rotation};
        auto preview=previews.lookup(previewKey);
        if(preview && !docColour) {
            BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),pwSmall,-phSmall,1,32,BI_RGB};
            StretchDIBits(dc,x,y,width,height,0,0,pwSmall,phSmall,preview,&info,DIB_RGB_COLORS,SRCCOPY);
        }
        if(rapid && !docColour && tab.worker && tab.worker->live() && !preview && !tab.worker->busy())
            tab.worker->submit({pageNo,pwSmall,phSmall,0,0,tab.rotation});
        for(int ty=std::max(0,tabHeight-y)/side*side;ty<height && y+ty<tabHeight+h;ty+=side) {
            for(int tx=std::max(0,left-x)/side*side;tx<width && x+tx<left+w;tx+=side) {
                int tw=std::min(side,width-tx),th=std::min(side,height-ty);
                vayu::TileKey key{tab.document.get(),pageNo,width,height,tx,ty,tab.rotation};
                auto pixels=cache.lookup(key);
                if(!pixels && tab.worker && tab.worker->live()) {
                    missingTile=true;
                    if(!rapid && !tab.worker->busy()) tab.worker->submit({pageNo,width,height,tx,ty,tab.rotation});
                    SetTimer(window,2,10,nullptr);continue;
                }
                if(!pixels) {
                    if(!page) page.reset(FPDF_LoadPage(tab.document->get(),pageNo));
                    if(!page) continue;
                    std::vector<unsigned char> data(static_cast<size_t>(tw)*th*4,255);
                    auto bitmap=FPDFBitmap_CreateEx(tw,th,FPDFBitmap_BGRx,data.data(),tw*4);
                    if(!bitmap) continue;
                    FPDF_RenderPageBitmap(bitmap,page.get(),-tx,-ty,width,height,tab.rotation,FPDF_ANNOT);
                    FPDFBitmap_Destroy(bitmap);
                    cache.put(key,std::move(data)); pixels=cache.lookup(key);
                }
                if(!pixels) continue;
                BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),tw,-th,1,32,BI_RGB};
                std::vector<unsigned char> coloured;
                if(docColour) {
                    coloured.assign(pixels,pixels+static_cast<size_t>(tw)*th*4);
                    for(size_t i=0;i<coloured.size();i+=4) {
                        auto* rgb=&coloured[i];
                        if(docColour==2) {for(int c=0;c<3;++c)rgb[c]=255-rgb[c];}
                        else {int lum=(rgb[0]*29+rgb[1]*150+rgb[2]*77)/256;rgb[0]=lum*196/255;rgb[1]=lum*226/255;rgb[2]=lum*248/255;}
                    }
                    pixels=coloured.data();
                }
                if(accelerated && composition.tile(dc,x+tx,y+ty,tw,th,pixels)) continue;
                SetDIBitsToDevice(dc,x+tx,y+ty,tw,th,0,0,0,th,pixels,&info,DIB_RGB_COLORS);
            }
        }
        bool match=!tab.matches.empty() && tab.matches[tab.matchIndex].page==pageNo;
        if(match || tab.selection.page==pageNo) {
            vayu::Text text(*tab.document,pageNo);
            if(match) text.highlight(dc,box,tab.matches[tab.matchIndex],RGB(220,140,0));
            if(tab.selection.page==pageNo) text.highlight(dc,box,tab.selection,RGB(30,100,230));
        }
        if(!tab.continuous && (pageNo+1)%columns==0) break;
        if(tab.worker && !tab.worker->busy() && !rapid && performanceMode!=1 && tab.query.empty()) {
            int next=pageNo+tab.direction;
            if(next>=0 && next<tab.document->pages() && (next<firstPage || next>=firstPage+columns)) {
                FS_SIZEF dim{};
                if(FPDF_GetPageSizeByIndexF(tab.document->get(),next,&dim) && dim.width>0 && dim.height>0 &&
                    std::isfinite(dim.width) && std::isfinite(dim.height)) {
                    double a=dim.width,b=dim.height;if(tab.rotation%2)std::swap(a,b);
                    int nw=std::max(1,int(128*a/std::max(a,b))),nh=std::max(1,int(128*b/std::max(a,b)));
                    vayu::TileKey key{tab.document.get(),next,nw,nh,0,0,tab.rotation};
                    if(!previews.lookup(key)) {tab.worker->submit({next,nw,nh,0,0,tab.rotation});SetTimer(window,2,15,nullptr);}
                }
            }
        }
    }
    auto statusText=L"Page "+std::to_wstring(tab.page+1)+L" / "+std::to_wstring(tab.document->pages())+
        L"     "+std::to_wstring(static_cast<long long>(std::min(1e8,tab.displayedZoom*100)))+L"%";
    SendMessageW(status,SB_SETTEXTW,0,reinterpret_cast<LPARAM>(statusText.c_str()));
    if(!missingTile && !tab.visible.empty()) SetPropW(window,L"VayuPDF.ViewportReady",reinterpret_cast<HANDLE>(1));
}
LRESULT CALLBACK procedure(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    switch(msg) {
    case WM_TIMER: {
        if(wp==2) {
            KillTimer(window,2);
            if(tabs.empty()) return 0;
            auto& t=tabs[active];vayu::TileRequest q{};std::vector<unsigned char> data;
            if(t.worker && t.worker->collect(q,data)) {
                vayu::TileKey key{t.document.get(),q.page,q.width,q.height,q.x,q.y,q.rotation};
                if(q.width<=128 && q.height<=128) previews.put(key,data);
                cache.put(key,std::move(data));
            }
            InvalidateRect(window,nullptr,FALSE);return 0;
        }
        KillTimer(window,1);
        if(tabs.empty()) return 0;
        auto& t=tabs[active];
        if(t.worker && t.worker->live()) {
            if(t.worker->searching()) {
                std::vector<vayu::TilePacket::Match> found;
                if(!t.worker->results(found)) {SetTimer(window,1,15,nullptr);return 0;}
                if(t.pendingGeneration==t.queryGeneration && !t.query.empty()) {
                    int page=static_cast<int>((static_cast<long long>(t.origin)+t.scanned)%t.document->pages());
                    bool first=t.matches.empty();
                    for(auto m:found) {
                        if(t.matches.size()>=100000)break;
                        t.matches.push_back({page,m.start,m.length});
                    }
                    if(first && !t.matches.empty()) t.page=page;
                    if(found.size()==1024 && found.back().start+found.back().length>t.searchStart)
                        t.searchStart=found.back().start+found.back().length;
                    else {++t.scanned;t.searchStart=0;}
                    refresh(window);
                }
            }
            if(!t.query.empty() && t.scanned<t.document->pages() && t.matches.size()<100000) {
                if(!t.worker->busy()) {
                    int page=static_cast<int>((static_cast<long long>(t.origin)+t.scanned)%t.document->pages());
                    t.pendingGeneration=t.queryGeneration;t.worker->search(page,t.query,t.exact,t.searchStart);
                }
                SetTimer(window,1,15,nullptr);
            }
            return 0;
        }
        if(t.query.empty() || t.scanned>=t.document->pages() || t.matches.size()>=100000) return 0;
        int page=static_cast<int>((static_cast<long long>(t.origin)+t.scanned)%t.document->pages());
        vayu::Text text(*t.document,page);
        auto search=text.text?FPDFText_FindStart(text.text,reinterpret_cast<FPDF_WIDESTRING>(t.query.c_str()),t.exact?FPDF_MATCHCASE:0,0):nullptr;
        bool first=t.matches.empty();
        if(search) {
            while(t.matches.size()<100000 && FPDFText_FindNext(search))
                t.matches.push_back({page,FPDFText_GetSchResultIndex(search),FPDFText_GetSchCount(search)});
            FPDFText_FindClose(search);
        }
        ++t.scanned; if(first && !t.matches.empty()) t.page=page;
        refresh(window); return 0;
    }
    case WM_MOUSEMOVE:
        if(resizingSidebar) {sidebar.width=std::clamp(GET_X_LPARAM(lp),120,480);RECT r{};GetClientRect(window,&r);sidebar.resize(tabHeight,r.bottom);InvalidateRect(window,nullptr,TRUE);return 0;}
        break;
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: {
        if(msg==WM_LBUTTONUP && resizingSidebar){resizingSidebar=false;ReleaseCapture();return 0;}
        if(msg==WM_LBUTTONDOWN && sidebar.inset() && abs(GET_X_LPARAM(lp)-sidebar.width)<=4) {resizingSidebar=true;SetCapture(window);return 0;}
        if(tabs.empty() || (msg==WM_LBUTTONUP && GetCapture()!=window)) return 0;
        auto& t=tabs[active]; int mx=GET_X_LPARAM(lp),my=GET_Y_LPARAM(lp);
        int i=-1,selected=-1;
        for(auto& visible:t.visible) {
            auto b=visible.box;
            if(mx>=b.x && my>=b.y && mx<b.x+b.w && my<b.y+b.h) {
                selected=visible.page; vayu::Text text(*t.document,selected);
                if(msg==WM_LBUTTONDOWN) {
                    int dest=vayu::followLink(window,*t.document,text,b,mx,my);
                    if(dest>=0 && dest<t.document->pages()) {t.page=dest;t.scroll=0;refresh(window);return 0;}
                }
                i=text.hit(b,mx,my); break;
            }
        }
        if(msg==WM_LBUTTONDOWN) { t.anchor=i; t.selection={selected,0,0}; if(i>=0) SetCapture(window); }
        else { ReleaseCapture(); if(t.anchor>=0 && i>=0 && selected==t.selection.page) t.selection={selected,std::min(i,t.anchor),abs(i-t.anchor)+1}; }
        refresh(window); return 0;
    }
    case WM_MOUSEHWHEEL: case WM_MOUSEWHEEL: {
        if(tabs.empty()) return 0;
        auto& t=tabs[active]; int delta=GET_WHEEL_DELTA_WPARAM(wp);
        if(t.worker && !t.worker->searching())t.worker->cancel();
        t.scrollingUntil=GetTickCount64()+100;t.direction=delta<0?1:-1;
        if(msg==WM_MOUSEHWHEEL || (GET_KEYSTATE_WPARAM(wp)&MK_SHIFT)) t.pan+=delta/2;
        else if(GET_KEYSTATE_WPARAM(wp)&MK_CONTROL) {
            POINT point{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(window,&point);
            double previous=t.zoom;t.zoom=std::clamp(t.zoom*std::pow(1.25,delta/120.),0.125,8.);
            double ratio=t.zoom/previous;RECT rect{};GetClientRect(window,&rect);
            double center=(sidebar.inset()+rect.right)*0.5;
            t.pan=std::clamp(static_cast<int>((t.pan+center-point.x)*ratio+point.x-center),-1000000,1000000);
            t.scroll=std::clamp(static_cast<int>((t.scroll+point.y-tabHeight)*ratio-point.y+tabHeight),0,1000000);
        }
        else if(t.continuous) {
            RECT rect{};GetClientRect(window,&rect);
            int h=std::max(1L,rect.bottom-tabHeight-22),cols=t.facing?2:1;
            auto rowHeight=[&](int page) {
                FS_SIZEF size{};
                if(!FPDF_GetPageSizeByIndexF(t.document->get(),page,&size)) return h;
                double pw=size.width,ph=size.height;if(t.rotation%2)std::swap(pw,ph);
                if(!(pw>0 && ph>0 && std::isfinite(pw) && std::isfinite(ph))) return h;
                double w=std::max(1L,rect.right-sidebar.inset())/double(cols);
                double scale=t.sizing==1?w/pw:t.sizing==2?GetDpiForWindow(window)/72.:std::min(w/pw,h/ph);
                return t.facing?std::max(h,int(h*t.zoom)):std::max(h,int(std::min(1000000.,ph*scale*t.zoom)));
            };
            t.scroll-=delta;
            int page=t.page-t.page%cols;
            while(t.scroll<0 && page>=cols){page-=cols;t.scroll+=rowHeight(page);}
            while(t.scroll>=rowHeight(page) && page+cols<t.document->pages()) {t.scroll-=rowHeight(page);page+=cols;}
            t.scroll=std::max(0,t.scroll);
            if(page+cols>=t.document->pages()) t.scroll=std::min(t.scroll,rowHeight(page)-h);
            t.page=page;
        } else t.page=std::clamp(t.page+(delta<0?1:-1),0,t.document->pages()-1);
        refresh(window);return 0;
    }
    case WM_SETTINGCHANGE: themeWindow(window);InvalidateRect(window,nullptr,TRUE);return 0;
    case WM_DPICHANGED: {
        auto r=reinterpret_cast<RECT*>(lp);SetWindowPos(window,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
        refresh(window);return 0;
    }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORSTATIC: case WM_CTLCOLORLISTBOX:
        if(dark()) {
            auto dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,RGB(235,235,235));SetBkColor(dc,RGB(54,54,56));
            SetDCBrushColor(dc,RGB(54,54,56));return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
        }
        break;
    case WM_KEYDOWN:
        if(wp==VK_ESCAPE && !(GetWindowLongPtrW(window,GWL_STYLE)&WS_OVERLAPPEDWINDOW)) { SendMessageW(window,WM_COMMAND,Fullscreen,0);return 0; }
        if(wp==VK_ESCAPE && !tabs.empty()) {
            tabs[active].matches.clear(); tabs[active].query.clear(); ++tabs[active].queryGeneration;if(tabs[active].worker && tabs[active].worker->searching())tabs[active].worker->cancel(); SetTimer(window,1,15,nullptr); refresh(window); return 0;
        }
        break;
    case WM_INITMENUPOPUP:
        if(reinterpret_cast<HMENU>(wp)==history) {
            while(GetMenuItemCount(history)>0) DeleteMenu(history,0,MF_BYPOSITION);
            for(size_t i=0;i<recent.size();++i) AppendMenuW(history,0,200+i,recent[i].first.c_str());
        }
        return 0;
    case WM_MEASUREITEM: if(wp==vayu::Sidebar::pageId) {reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->itemHeight=98;return TRUE;}break;
    case WM_DRAWITEM: if(wp==vayu::Sidebar::pageId) {sidebar.draw(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));return TRUE;}break;
    case WM_CREATE: {
        sidebar.create(window);
        toolbar=CreateWindowW(TOOLBARCLASSNAMEW,L"",WS_CHILD|WS_VISIBLE|TBSTYLE_FLAT|TBSTYLE_TOOLTIPS|CCS_TOP,0,0,0,0,window,nullptr,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(toolbar,TB_BUTTONSTRUCTSIZE,sizeof(TBBUTTON),0);
        SendMessageW(toolbar,TB_LOADIMAGES,IDB_STD_SMALL_COLOR,reinterpret_cast<LPARAM>(HINST_COMMCTRL));
        struct Tool {int cmd,image;const wchar_t* label;};
        Tool tools[]={{Open,STD_FILEOPEN,L"Open"},{Print,STD_PRINT,L"Print"},{Previous,I_IMAGENONE,L"‹"},{Next,I_IMAGENONE,L"›"},
            {Smaller,I_IMAGENONE,L"−"},{Larger,I_IMAGENONE,L"+"},{Fit,I_IMAGENONE,L"Fit page"},{FitWidth,I_IMAGENONE,L"Fit width"},
            {Rotate,I_IMAGENONE,L"Rotate"},{Find,STD_FIND,L"Find"},{Fullscreen,I_IMAGENONE,L"Full screen"}};
        for(auto& tool:tools) {
            TBBUTTON b{};b.iBitmap=tool.image;b.idCommand=tool.cmd;b.fsState=TBSTATE_ENABLED;b.fsStyle=BTNS_BUTTON|BTNS_AUTOSIZE;
            b.iString=reinterpret_cast<INT_PTR>(tool.label);
            if(tool.image<0)b.fsStyle|=BTNS_SHOWTEXT;
            SendMessageW(toolbar,TB_ADDBUTTONS,1,reinterpret_cast<LPARAM>(&b));
        }
        pageEntry=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_NUMBER,0,0,0,0,window,nullptr,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(pageEntry,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE);
        status=CreateWindowW(STATUSCLASSNAMEW,L"Ready",WS_CHILD|WS_VISIBLE,0,0,0,0,window,nullptr,GetModuleHandleW(nullptr),nullptr);
        strip=CreateWindowW(WC_TABCONTROLW,L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP,0,0,0,tabHeight,
            window,nullptr,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(strip,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE);
        return 0;
    }
    case WM_NOTIFY: {
        int target=sidebar.notify(reinterpret_cast<NMHDR*>(lp));
        if(!tabs.empty() && target>=0 && target<tabs[active].document->pages()) {tabs[active].page=target;tabs[active].scroll=0;refresh(window);}
        if(reinterpret_cast<NMHDR*>(lp)->hwndFrom==strip && reinterpret_cast<NMHDR*>(lp)->code==TCN_SELCHANGE) {
            int selected=TabCtrl_GetCurSel(strip);
            if(selected>=0) { active=selected; refresh(window); }
        }
        return 0;
    }
    case WM_SIZE: {
        SendMessageW(toolbar,TB_AUTOSIZE,0,0);RECT tr{};GetWindowRect(toolbar,&tr);
        int top=std::max(24L,tr.bottom-tr.top);tabHeight=top+27;
        sidebar.resize(tabHeight,HIWORD(lp)-22);
        MoveWindow(strip,0,top,std::max(1,int(LOWORD(lp))-62),27,TRUE);
        MoveWindow(pageEntry,std::max(0,int(LOWORD(lp))-60),top+2,56,22,TRUE);
        SendMessageW(status,WM_SIZE,0,0);return 0;
    }
    case WM_COMMAND: {
        auto cmd=LOWORD(wp);
        if(pageEntry && reinterpret_cast<HWND>(lp)==pageEntry) return 0;
        if(cmd>=AutomaticTheme && cmd<=DarkTheme) {theme=cmd-AutomaticTheme;themeWindow(window);refresh(window);}
        else if(cmd==Hardware) {accelerated=!accelerated;CheckMenuItem(GetMenu(window),Hardware,MF_BYCOMMAND|(accelerated?MF_CHECKED:MF_UNCHECKED));refresh(window);}
        else if(cmd==Defaults) ShellExecuteW(window,L"open",L"ms-settings:defaultapps",nullptr,nullptr,SW_SHOWNORMAL);
        else if(cmd>=NormalColour && cmd<=Invert) {docColour=cmd-NormalColour;refresh(window);}
        else if(cmd>=Balanced && cmd<=Performance) {performanceMode=cmd-Balanced;budget();}
        else if(cmd==SidebarView || (cmd==vayu::Sidebar::comboId && HIWORD(wp)==CBN_SELCHANGE)) {
            if(cmd==SidebarView) sidebar.toggle();else sidebar.selectView();
            RECT r{};GetClientRect(window,&r);sidebar.resize(tabHeight,r.bottom);refresh(window);
        } else if(cmd==vayu::Sidebar::pageId && HIWORD(wp)==LBN_SELCHANGE && !tabs.empty()) {
            int n=sidebar.selected();if(n>=0){tabs[active].page=n;tabs[active].scroll=0;refresh(window);}
        } else if(cmd>=200 && cmd<200+recent.size()) {auto path=recent[cmd-200].first;open(window,path);}
        else if(cmd==Restore || cmd==Remember || cmd==ClearHistory) {
            if(cmd==Restore) restoreSession=!restoreSession;
            if(cmd==Remember) rememberPosition=!rememberPosition;
            if(cmd==ClearHistory) {recent.clear();for(auto& tab:tabs)tab.includeInHistory=false;saveSettings();}
            CheckMenuItem(GetMenu(window),Restore,MF_BYCOMMAND|(restoreSession?MF_CHECKED:MF_UNCHECKED));
            CheckMenuItem(GetMenu(window),Remember,MF_BYCOMMAND|(rememberPosition?MF_CHECKED:MF_UNCHECKED));
        }
        else if(cmd>=100 && cmd<107) {cacheChoice=cmd-100;budget();}
        else if(cmd==Fullscreen) {
            static WINDOWPLACEMENT saved{sizeof(saved)};static HMENU oldMenu{};
            auto style=GetWindowLongPtrW(window,GWL_STYLE);
            if(style & WS_OVERLAPPEDWINDOW) {
                oldMenu=GetMenu(window);GetWindowPlacement(window,&saved);MONITORINFO m{sizeof(m)};
                GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&m);
                SetMenu(window,nullptr);SetWindowLongPtrW(window,GWL_STYLE,style & ~WS_OVERLAPPEDWINDOW);
                SetWindowPos(window,HWND_TOP,m.rcMonitor.left,m.rcMonitor.top,m.rcMonitor.right-m.rcMonitor.left,m.rcMonitor.bottom-m.rcMonitor.top,SWP_FRAMECHANGED);
            } else {
                SetWindowLongPtrW(window,GWL_STYLE,style|WS_OVERLAPPEDWINDOW);SetMenu(window,oldMenu);SetWindowPlacement(window,&saved);
                SetWindowPos(window,nullptr,0,0,0,0,SWP_NOSIZE|SWP_NOMOVE|SWP_NOZORDER|SWP_FRAMECHANGED);
            }
        } else if (cmd==Open) {
            std::vector<wchar_t> path(32768);
            OPENFILENAMEW dialog{sizeof(dialog)};
            dialog.hwndOwner=window; dialog.lpstrFile=path.data(); dialog.nMaxFile=static_cast<DWORD>(path.size());
            dialog.lpstrFilter=L"PDF documents\0*.pdf\0All files\0*.*\0";
            dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
            if(GetOpenFileNameW(&dialog)) open(window,path.data());
        } else if(!tabs.empty()) {
            auto& tab=tabs[active];
            int oldPage=tab.page;
            switch(cmd) {
            case Properties: {
                LARGE_INTEGER size{};GetFileSizeEx(reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(tab.document->file()))),&size);
                auto details=tab.source.wstring()+L"\n\nPages: "+std::to_wstring(tab.document->pages())+L"\nBytes: "+std::to_wstring(size.QuadPart);
                MessageBoxW(window,details.c_str(),L"Document properties",MB_OK);break;
            }
            case FitWidth:defaultSizing=tab.sizing=1;tab.zoom=1;tab.scroll=0;break;
            case Actual:defaultSizing=tab.sizing=2;tab.zoom=1;tab.scroll=0;break;
            case Rotate: tab.rotation=(tab.rotation+1)%4;break;
            case Continuous: tab.continuous=!tab.continuous;tab.facing=false;defaultLayout=tab.continuous?0:1;tab.scroll=0;break;
            case Facing: tab.facing=!tab.facing;tab.continuous=true;defaultLayout=tab.facing?2:0;tab.scroll=0;break;
            case CustomZoom: {
                vayu::Prompt input{L"Zoom percentage",std::to_wstring(static_cast<int>(std::min(800.,tab.displayedZoom*100)))};
                if(vayu::prompt(window,input)) {
                    wchar_t* end;double n=wcstod(input.value.c_str(),&end);
                    if(!*end && n>=12.5 && n<=800) {tab.sizing=2;tab.zoom=n/100;tab.scroll=0;}
                }
                break;
            }
            case Find: {
                vayu::Prompt input{L"Find text",tab.query};
                if(vayu::prompt(window,input)) {
                    tab.query=input.value; tab.origin=tab.page; tab.scanned=0;tab.searchStart=0;++tab.queryGeneration; tab.matches.clear(); tab.matchIndex=0;
                }
                break;
            }
            case Case: ++tab.queryGeneration;tab.searchStart=0;tab.exact=!tab.exact; tab.scanned=0; tab.matches.clear(); tab.matchIndex=0;
                CheckMenuItem(GetMenu(window),Case,MF_BYCOMMAND|(tab.exact?MF_CHECKED:MF_UNCHECKED)); break;
            case NextHit: case PrevHit:
                if(!tab.matches.empty()) {
                    auto n=tab.matches.size(); tab.matchIndex=(tab.matchIndex+(cmd==NextHit?1:n-1))%n;
                    tab.page=tab.matches[tab.matchIndex].page;
                }
                break;
            case SelectText: case Copy: {
                vayu::Text text(*tab.document,cmd==Copy && tab.selection.page>=0 ? tab.selection.page : tab.page);
                if(cmd==SelectText && text.text) {
                    tab.selection={tab.page,0,FPDFText_CountChars(text.text)};
                    if(!tab.selection.count) MessageBoxW(window,L"No searchable text on this page.",L"VayuPDF",MB_OK);
                } else if(cmd==Copy && tab.selection.page>=0) text.copy(window,tab.selection);
                break;
            }
            case Print: printSeparately(window,tab.source); break;
            case First: tab.page=0; break;
            case Last: tab.page=tab.document->pages()-1; break;
            case PrevTab: active=(active+tabs.size()-1)%tabs.size(); break;
            case Jump: {
                vayu::Prompt input{L"Go to page",std::to_wstring(tab.page+1)};
                if(vayu::prompt(window,input)) {
                    wchar_t* end=nullptr; auto n=wcstol(input.value.c_str(),&end,10);
                    if(*end==0 && n>=1 && n<=tab.document->pages()) tab.page=n-1;
                }
                break;
            }
            case Close: sidebar.document(nullptr,0);recordPosition(tab);cache.forget(tab.document.get());previews.forget(tab.document.get());sidebar.forget(tab.document.get());TabCtrl_DeleteItem(strip,static_cast<int>(active)); tabs.erase(tabs.begin()+active); active=active?active-1:0; break;
            case NextTab: active=(active+1)%tabs.size(); break;
            case Previous: tab.page=std::max(0,tab.page-1); break;
            case Next: tab.page=std::min(tab.document->pages()-1,tab.page+1); break;
            case Smaller: tab.zoom=std::max(0.125,tab.zoom/1.25); break;
            case Larger: tab.zoom=std::min(8.0,tab.zoom*1.25); break;
            case Fit: defaultSizing=tab.sizing=0;tab.scroll=0;tab.zoom=1; break;
            }
            if(cmd!=Close && !tabs.empty() && tabs[active].page!=oldPage) tabs[active].scroll=0;
            refresh(window);
        }
        return 0;
    }
    case WM_DROPFILES: {
        auto drop=reinterpret_cast<HDROP>(wp);
        auto count=DragQueryFileW(drop,0xffffffff,nullptr,0);
        for(UINT i=0;i<count;++i) {
            std::vector<wchar_t> path(1+DragQueryFileW(drop,i,nullptr,0));
            if(DragQueryFileW(drop,i,path.data(),static_cast<UINT>(path.size()))) open(window,path.data());
        }
        DragFinish(drop); return 0;
    }
    case WM_PRINTCLIENT: if(wp) paint(window,reinterpret_cast<HDC>(wp));return 0;
    case WM_PAINT: { PAINTSTRUCT ps{}; auto dc=BeginPaint(window,&ps); paint(window,dc); EndPaint(window,&ps); return 0; }
    case WM_DESTROY: saveSettings();sidebar.document(nullptr,0);tabs.clear(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window,msg,wp,lp);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show) {
    int count=0;auto workerArgs=CommandLineToArgvW(GetCommandLineW(),&count);
    if(workerArgs && count==6 && wcscmp(workerArgs[1],L"--tile-worker")==0) {
        std::array<HANDLE,4> handles{};
        for(int i=0;i<4;++i) handles[i]=reinterpret_cast<HANDLE>(_wcstoui64(workerArgs[i+2],nullptr,10));
        LocalFree(workerArgs);
        return vayu::runTileWorker(handles[0],handles[1],handles[2],handles[3]);
    }
    LocalFree(workerArgs);
    if(!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) SetProcessDPIAware();
    OleInitialize(nullptr);
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_TAB_CLASSES|ICC_TREEVIEW_CLASSES|ICC_BAR_CLASSES}; InitCommonControlsEx(&controls);
    FPDF_InitLibrary();
    WNDCLASSW wc{}; wc.hInstance=instance; wc.lpfnWndProc=procedure; wc.lpszClassName=L"VayuPdfWindow";
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW); wc.hbrBackground=GetSysColorBrush(COLOR_WINDOW);
    wc.style=CS_HREDRAW|CS_VREDRAW;
    RegisterClassW(&wc);
    prefs=std::make_unique<vayu::Preferences>();
    cacheChoice=std::clamp(prefs->number(L"Reader",L"Cache",0),0,6);
    theme=std::clamp(prefs->number(L"Reader",L"Theme",0),0,2);accelerated=prefs->number(L"Reader",L"Hardware",1)!=0;
    docColour=std::clamp(prefs->number(L"Reader",L"Colour",0),0,2);
    defaultLayout=std::clamp(prefs->number(L"Reader",L"Layout",0),0,2);
    defaultSizing=std::clamp(prefs->number(L"Reader",L"Sizing",0),0,2);
    performanceMode=std::clamp(prefs->number(L"Reader",L"Performance",0),0,2);
    restoreSession=prefs->number(L"Reader",L"Restore",0)!=0;
    rememberPosition=prefs->number(L"Reader",L"Position",1)!=0;
    for(int i=0;i<20;++i) {
        auto key=std::to_wstring(i);auto path=prefs->string(L"Recent",key.c_str());
        if(path.empty()) break;recent.emplace_back(path,prefs->number(L"Page",key.c_str(),0));
    }
    HMENU menu=CreateMenu(), file=CreatePopupMenu(), view=CreatePopupMenu();
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)file,L"&File"); AppendMenuW(menu,MF_POPUP,(UINT_PTR)view,L"&View");
    HMENU edit=CreatePopupMenu(); AppendMenuW(menu,MF_POPUP,(UINT_PTR)edit,L"&Edit");
    AppendMenuW(edit,0,Find,L"&Find…\tCtrl+F"); AppendMenuW(edit,0,Case,L"Match case");
    AppendMenuW(edit,0,NextHit,L"Next result\tF3"); AppendMenuW(edit,0,PrevHit,L"Previous result\tShift+F3");
    AppendMenuW(edit,0,SelectText,L"Select page text\tCtrl+A"); AppendMenuW(edit,0,Copy,L"&Copy\tCtrl+C");
    AppendMenuW(file,0,Open,L"&Open…\tCtrl+O"); AppendMenuW(file,0,Close,L"&Close\tCtrl+W");
    history=CreatePopupMenu();AppendMenuW(file,MF_POPUP,(UINT_PTR)history,L"Recent documents");
    for(size_t i=0;i<recent.size();++i) AppendMenuW(history,0,200+i,recent[i].first.c_str());
    AppendMenuW(file,restoreSession?MF_CHECKED:0,Restore,L"Restore session at startup");
    AppendMenuW(file,rememberPosition?MF_CHECKED:0,Remember,L"Remember reading position");
    AppendMenuW(file,0,ClearHistory,L"Clear recent history");
    AppendMenuW(file,0,Print,L"&Print…\tCtrl+P");
    AppendMenuW(view,0,NextTab,L"Next &document\tCtrl+Tab"); AppendMenuW(view,0,Previous,L"&Previous page");
    HMENU limits=CreatePopupMenu();AppendMenuW(view,MF_POPUP,(UINT_PTR)limits,L"Render cache");
    for(size_t i=0;i<cacheMiB.size();++i) AppendMenuW(limits,0,100+i,i?(std::to_wstring(cacheMiB[i])+L" MiB").c_str():L"Automatic");
    AppendMenuW(file,0,Properties,L"Document properties");AppendMenuW(file,0,Defaults,L"Default reader settings");
    HMENU themes=CreatePopupMenu();AppendMenuW(view,MF_POPUP,(UINT_PTR)themes,L"Window theme");
    AppendMenuW(themes,0,AutomaticTheme,L"Windows system");AppendMenuW(themes,0,LightTheme,L"Light");AppendMenuW(themes,0,DarkTheme,L"Neutral dark");
    AppendMenuW(view,accelerated?MF_CHECKED:0,Hardware,L"Hardware composition");
    HMENU colours=CreatePopupMenu();AppendMenuW(view,MF_POPUP,(UINT_PTR)colours,L"Document colours");
    AppendMenuW(colours,0,NormalColour,L"Original");AppendMenuW(colours,0,Sepia,L"Sepia");AppendMenuW(colours,0,Invert,L"Inverted");
    HMENU modes=CreatePopupMenu();AppendMenuW(view,MF_POPUP,(UINT_PTR)modes,L"Performance mode");
    AppendMenuW(modes,0,Balanced,L"Balanced");AppendMenuW(modes,0,LowMemory,L"Low memory");AppendMenuW(modes,0,Performance,L"Performance");
    AppendMenuW(view,0,Actual,L"Actual size");AppendMenuW(view,0,FitWidth,L"Fit width");
    AppendMenuW(view,0,SidebarView,L"Show or hide sidebar");
    AppendMenuW(view,0,Continuous,L"Toggle continuous scrolling");AppendMenuW(view,0,Facing,L"Two-page spread");AppendMenuW(view,0,Rotate,L"Rotate clockwise");
    AppendMenuW(view,0,CustomZoom,L"Custom zoom…");AppendMenuW(view,0,Fullscreen,L"Full screen\tF11");
    AppendMenuW(view,0,Jump,L"&Go to page…\tCtrl+G");
    AppendMenuW(view,0,Next,L"&Next page"); AppendMenuW(view,0,Smaller,L"Zoom &out");
    AppendMenuW(view,0,Larger,L"Zoom &in"); AppendMenuW(view,0,Fit,L"&Fit page");
    HWND window=CreateWindowW(wc.lpszClassName,L"VayuPDF",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,
        960,720,nullptr,menu,instance,nullptr);
    if (!window) { FPDF_DestroyLibrary(); return 1; }
    themeWindow(window);DragAcceptFiles(window,TRUE);
    int argc=0; auto args=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(args && argc==3 && wcscmp(args[1],L"--print-file")==0) {
        open(window,args[2]);LocalFree(args);
        if(!tabs.empty())vayu::print(window,*tabs.front().document,tabs.front().name);
        prefs.reset();DestroyWindow(window);FPDF_DestroyLibrary();OleUninitialize();return 0;
    }
    for(int i=1;args && i<argc;++i) open(window,args[i]);
    if(argc==1 && restoreSession) {
        for(int i=0;i<64;++i) {
            auto path=prefs->string(L"Session",std::to_wstring(i).c_str());
            if(path.empty()) break;if(GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES) open(window,path);
        }
    }
    LocalFree(args); ShowWindow(window,show);
    ACCEL keys[]={{FCONTROL|FVIRTKEY,'0',Actual},{FCONTROL|FVIRTKEY,'1',Fit},{FCONTROL|FVIRTKEY,'2',FitWidth},{FVIRTKEY,VK_F11,Fullscreen},{FCONTROL|FVIRTKEY,'F',Find},{FSHIFT|FVIRTKEY,VK_F3,PrevHit},{FVIRTKEY,VK_F3,NextHit},
        {FCONTROL|FVIRTKEY,'A',SelectText},{FCONTROL|FVIRTKEY,'C',Copy},{FVIRTKEY,VK_HOME,First},{FVIRTKEY,VK_END,Last},{FCONTROL|FSHIFT|FVIRTKEY,VK_TAB,PrevTab},{FCONTROL|FVIRTKEY,'G',Jump},{FCONTROL|FVIRTKEY,'P',Print},{FCONTROL|FVIRTKEY,'O',Open},{FCONTROL|FVIRTKEY,'W',Close},{FCONTROL|FVIRTKEY,VK_TAB,NextTab},
        {FVIRTKEY,VK_NEXT,Next},{FVIRTKEY,VK_PRIOR,Previous},{FCONTROL|FVIRTKEY,VK_OEM_PLUS,Larger},{FCONTROL|FVIRTKEY,VK_OEM_MINUS,Smaller}};
    auto accelerators=CreateAcceleratorTableW(keys,sizeof(keys)/sizeof(*keys));
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0) if(msg.hwnd==pageEntry && msg.message==WM_KEYDOWN && msg.wParam==VK_RETURN && !tabs.empty()) {
        wchar_t n[16]{};GetWindowTextW(pageEntry,n,16);int page=_wtoi(n);
        if(page>=1 && page<=tabs[active].document->pages()) {tabs[active].page=page-1;tabs[active].scroll=0;}
        SetFocus(window);refresh(window);
    } else if(!TranslateAcceleratorW(window,accelerators,&msg)) {
        TranslateMessage(&msg); DispatchMessageW(&msg);
    }
    DestroyAcceleratorTable(accelerators); FPDF_DestroyLibrary(); OleUninitialize(); return 0;
}

// SPDX-License-Identifier: MIT
#include "../pdf/document.hpp"
#include "../printing/print.hpp"
#include <commdlg.h>
#include <shellapi.h>
#include <commctrl.h>
#include "prompt.hpp"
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
};
std::vector<Tab> tabs;
size_t active = 0;
HWND strip{};
constexpr int tabHeight=28;
enum Command { Open = 1, Close, NextTab, Previous, Next, Smaller, Larger, Fit, Print, Jump, First, Last, PrevTab };
void refresh(HWND window) {
    std::wstring title = L"VayuPDF";
    if (!tabs.empty()) {
        const auto& t = tabs[active];
        title = t.name + L"  •  " + std::to_wstring(t.page + 1) + L" / " +
            std::to_wstring(t.document->pages()) + L"  —  VayuPDF";
    }
    TabCtrl_SetCurSel(strip,static_cast<int>(active));
    SetWindowTextW(window, title.c_str());
    InvalidateRect(window, nullptr, TRUE);
}
void open(HWND window, const std::filesystem::path& path) {
    try {
        std::unique_ptr<vayu::Document> doc;
        try { doc=std::make_unique<vayu::Document>(path); }
        catch(const vayu::PasswordRequired&) {
            while(!doc) {
                vayu::Prompt password{L"Enter document password",{}};
                if(!vayu::prompt(window,password,true)) return;
                int n=WideCharToMultiByte(CP_UTF8,0,password.value.c_str(),-1,nullptr,0,nullptr,nullptr);
                std::vector<char> utf8(n);
                WideCharToMultiByte(CP_UTF8,0,password.value.c_str(),-1,utf8.data(),n,nullptr,nullptr);
                SecureZeroMemory(password.value.data(),password.value.size()*sizeof(wchar_t));
                try { doc=std::make_unique<vayu::Document>(path,utf8.data()); }
                catch(const vayu::PasswordRequired&) { MessageBoxW(window,L"Incorrect password.",L"VayuPDF",MB_ICONWARNING); }
                SecureZeroMemory(utf8.data(),utf8.size());
            }
        }
        if (!doc->pages()) throw std::runtime_error("The document has no pages.");
        tabs.push_back({path.filename().wstring(), std::move(doc)});
        active = tabs.size() - 1;
        TCITEMW item{}; item.mask=TCIF_TEXT; item.pszText=tabs.back().name.data();
        TabCtrl_InsertItem(strip,static_cast<int>(active),&item);
        refresh(window);
    } catch (const std::exception& e) { MessageBoxA(window, e.what(), "Open PDF", MB_ICONERROR); }
}
void paint(HWND window, HDC dc) {
    RECT r{};
    GetClientRect(window, &r);
    if (tabs.empty()) {
        DrawTextW(dc,L"Open a PDF with Ctrl+O, or drop one here.",-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        return;
    }
    const auto& tab = tabs[active];
    int w = r.right, h = r.bottom-tabHeight;
    if (w <= 0 || h <= 0 || static_cast<long long>(w)*h > 16000000) return;
    using Page = std::unique_ptr<std::remove_pointer_t<FPDF_PAGE>, decltype(&FPDF_ClosePage)>;
    Page page(FPDF_LoadPage(tab.document->get(),tab.page),FPDF_ClosePage);
    if (!page) return;
    double pw = FPDF_GetPageWidthF(page.get()), ph = FPDF_GetPageHeightF(page.get());
    if (!(pw > 0 && ph > 0 && std::isfinite(pw) && std::isfinite(ph))) return;
    double scale = std::min(w/pw,h/ph)*tab.zoom;
    int width = std::max(1,static_cast<int>(pw*scale));
    int height = std::max(1,static_cast<int>(ph*scale));
    using Bitmap = std::unique_ptr<std::remove_pointer_t<FPDF_BITMAP>, decltype(&FPDFBitmap_Destroy)>;
    Bitmap bitmap(FPDFBitmap_Create(w,h,0),FPDFBitmap_Destroy);
    if (!bitmap) return;
    FPDFBitmap_FillRect(bitmap.get(),0,0,w,h,0xffdddddd);
    int x=(w-width)/2, y=(h-height)/2;
    FPDFBitmap_FillRect(bitmap.get(),x,y,width,height,0xffffffff);
    FPDF_RenderPageBitmap(bitmap.get(),page.get(),x,y,width,height,0,FPDF_ANNOT);
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
    SetDIBitsToDevice(dc,0,tabHeight,w,h,0,0,0,h,FPDFBitmap_GetBuffer(bitmap.get()),&info,DIB_RGB_COLORS);
}
LRESULT CALLBACK procedure(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    switch(msg) {
    case WM_CREATE:
        strip=CreateWindowW(WC_TABCONTROLW,L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP,0,0,0,tabHeight,
            window,nullptr,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(strip,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE);
        return 0;
    case WM_NOTIFY:
        if(reinterpret_cast<NMHDR*>(lp)->hwndFrom==strip && reinterpret_cast<NMHDR*>(lp)->code==TCN_SELCHANGE) {
            int selected=TabCtrl_GetCurSel(strip);
            if(selected>=0) { active=selected; refresh(window); }
        }
        return 0;
    case WM_SIZE: MoveWindow(strip,0,0,LOWORD(lp),tabHeight,TRUE); return 0;
    case WM_COMMAND: {
        auto cmd=LOWORD(wp);
        if (cmd==Open) {
            std::vector<wchar_t> path(32768);
            OPENFILENAMEW dialog{sizeof(dialog)};
            dialog.hwndOwner=window; dialog.lpstrFile=path.data(); dialog.nMaxFile=static_cast<DWORD>(path.size());
            dialog.lpstrFilter=L"PDF documents\0*.pdf\0All files\0*.*\0";
            dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
            if(GetOpenFileNameW(&dialog)) open(window,path.data());
        } else if(!tabs.empty()) {
            auto& tab=tabs[active];
            switch(cmd) {
            case Print: vayu::print(window,*tab.document,tab.name); break;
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
            case Close: TabCtrl_DeleteItem(strip,static_cast<int>(active)); tabs.erase(tabs.begin()+active); active=active?active-1:0; break;
            case NextTab: active=(active+1)%tabs.size(); break;
            case Previous: tab.page=std::max(0,tab.page-1); break;
            case Next: tab.page=std::min(tab.document->pages()-1,tab.page+1); break;
            case Smaller: tab.zoom=std::max(0.125,tab.zoom/1.25); break;
            case Larger: tab.zoom=std::min(8.0,tab.zoom*1.25); break;
            case Fit: tab.zoom=1; break;
            }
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
    case WM_PAINT: { PAINTSTRUCT ps{}; auto dc=BeginPaint(window,&ps); paint(window,dc); EndPaint(window,&ps); return 0; }
    case WM_DESTROY: tabs.clear(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window,msg,wp,lp);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show) {
    SetProcessDPIAware();
    OleInitialize(nullptr);
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_TAB_CLASSES}; InitCommonControlsEx(&controls);
    FPDF_InitLibrary();
    WNDCLASSW wc{}; wc.hInstance=instance; wc.lpfnWndProc=procedure; wc.lpszClassName=L"VayuPdfWindow";
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW); wc.hbrBackground=GetSysColorBrush(COLOR_WINDOW);
    wc.style=CS_HREDRAW|CS_VREDRAW;
    RegisterClassW(&wc);
    HMENU menu=CreateMenu(), file=CreatePopupMenu(), view=CreatePopupMenu();
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)file,L"&File"); AppendMenuW(menu,MF_POPUP,(UINT_PTR)view,L"&View");
    AppendMenuW(file,0,Open,L"&Open…\tCtrl+O"); AppendMenuW(file,0,Close,L"&Close\tCtrl+W");
    AppendMenuW(file,0,Print,L"&Print…\tCtrl+P");
    AppendMenuW(view,0,NextTab,L"Next &document\tCtrl+Tab"); AppendMenuW(view,0,Previous,L"&Previous page");
    AppendMenuW(view,0,Jump,L"&Go to page…\tCtrl+G");
    AppendMenuW(view,0,Next,L"&Next page"); AppendMenuW(view,0,Smaller,L"Zoom &out");
    AppendMenuW(view,0,Larger,L"Zoom &in"); AppendMenuW(view,0,Fit,L"&Fit page");
    HWND window=CreateWindowW(wc.lpszClassName,L"VayuPDF",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,
        960,720,nullptr,menu,instance,nullptr);
    if (!window) { FPDF_DestroyLibrary(); return 1; }
    DragAcceptFiles(window,TRUE);
    int argc=0; auto args=CommandLineToArgvW(GetCommandLineW(),&argc);
    for(int i=1;args && i<argc;++i) open(window,args[i]);
    LocalFree(args); ShowWindow(window,show);
    ACCEL keys[]={{FVIRTKEY,VK_HOME,First},{FVIRTKEY,VK_END,Last},{FCONTROL|FSHIFT|FVIRTKEY,VK_TAB,PrevTab},{FCONTROL|FVIRTKEY,'G',Jump},{FCONTROL|FVIRTKEY,'P',Print},{FCONTROL|FVIRTKEY,'O',Open},{FCONTROL|FVIRTKEY,'W',Close},{FCONTROL|FVIRTKEY,VK_TAB,NextTab},
        {FVIRTKEY,VK_NEXT,Next},{FVIRTKEY,VK_PRIOR,Previous},{FCONTROL|FVIRTKEY,VK_OEM_PLUS,Larger},{FCONTROL|FVIRTKEY,VK_OEM_MINUS,Smaller}};
    auto accelerators=CreateAcceleratorTableW(keys,sizeof(keys)/sizeof(*keys));
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0) if(!TranslateAcceleratorW(window,accelerators,&msg)) {
        TranslateMessage(&msg); DispatchMessageW(&msg);
    }
    DestroyAcceleratorTable(accelerators); FPDF_DestroyLibrary(); OleUninitialize(); return 0;
}

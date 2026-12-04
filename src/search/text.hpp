#pragma once
#include "../pdf/document.hpp"
#include <fpdf_text.h>
#include <algorithm>
#include <vector>
namespace vayu {
struct Span { int page=-1, start=0, count=0; };
struct Bounds { int x=0,y=0,w=0,h=0,rotation=0; };
struct Text {
    FPDF_PAGE page;
    FPDF_TEXTPAGE text;
    Text(Document& doc,int index):page(FPDF_LoadPage(doc.get(),index)),text(page?FPDFText_LoadPage(page):nullptr) {}
    Text(const Text&)=delete;
    ~Text(){ if(text) FPDFText_ClosePage(text); if(page) FPDF_ClosePage(page); }
    int hit(Bounds b,int x,int y) {
        double px,py;
        if(!text || !FPDF_DeviceToPage(page,b.x,b.y,b.w,b.h,b.rotation,x,y,&px,&py)) return -1;
        return FPDFText_GetCharIndexAtPos(text,px,py,6,6);
    }
    void highlight(HDC dc,Bounds b,Span span,COLORREF color) {
        if(!text || span.count<=0) return;
        int n=FPDFText_CountRects(text,span.start,span.count);
        HBRUSH brush=CreateSolidBrush(color);
        for(int i=0;i<n;++i) {
            double l,t,r,bot; int x1,y1,x2,y2;
            if(!FPDFText_GetRect(text,i,&l,&t,&r,&bot)) continue;
            if(!FPDF_PageToDevice(page,b.x,b.y,b.w,b.h,b.rotation,l,t,&x1,&y1) ||
               !FPDF_PageToDevice(page,b.x,b.y,b.w,b.h,b.rotation,r,bot,&x2,&y2)) continue;
            RECT rect{std::min(x1,x2)-1,std::min(y1,y2)-1,std::max(x1,x2)+1,std::max(y1,y2)+1};
            FrameRect(dc,&rect,brush);
        }
        DeleteObject(brush);
    }
    void copy(HWND window,Span span) {
        if(!text || span.count<=0 || span.count>4000000) return;
        std::vector<unsigned short> chars(static_cast<size_t>(span.count)+1);
        int n=FPDFText_GetText(text,span.start,span.count,chars.data());
        if(n<=1 || static_cast<size_t>(n)>chars.size()) return;
        auto mem=GlobalAlloc(GMEM_MOVEABLE,n*sizeof(unsigned short)); if(!mem) return;
        auto ptr=GlobalLock(mem); if(!ptr) { GlobalFree(mem); return; }
        memcpy(ptr,chars.data(),n*sizeof(unsigned short)); GlobalUnlock(mem);
        if(OpenClipboard(window)) {
            if(EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,mem)) mem=nullptr;
            CloseClipboard();
        }
        if(mem) GlobalFree(mem);
    }
};
}

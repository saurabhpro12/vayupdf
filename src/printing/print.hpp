#pragma once
#include "../pdf/document.hpp"
#include <commdlg.h>
#include <algorithm>
#include <cmath>

namespace vayu {
// Render through bounded bands even when the selected printer exposes very high DPI.
inline bool printPage(HDC dc, FPDF_PAGE page) {
    int paperWidth=GetDeviceCaps(dc,HORZRES), paperHeight=GetDeviceCaps(dc,VERTRES);
    double pw=FPDF_GetPageWidthF(page), ph=FPDF_GetPageHeightF(page);
    if (!(std::isfinite(pw) && std::isfinite(ph) && pw>0 && ph>0 && paperWidth>0 && paperHeight>0)) return false;
    double scale=std::min(paperWidth/pw,paperHeight/ph);
    int w=std::max(1,static_cast<int>(pw*scale)), h=std::max(1,static_cast<int>(ph*scale));
    if(w>100000 || h>100000) return false;
    int rows=std::min(256,4000000/w);
    for(int y=0;y<h;y+=rows) {
        int band=std::min(rows,h-y);
        auto bmp=FPDFBitmap_Create(w,band,0);
        if(!bmp) return false;
        FPDFBitmap_FillRect(bmp,0,0,w,band,0xffffffff);
        FPDF_RenderPageBitmap(bmp,page,0,-y,w,h,0,FPDF_PRINTING|FPDF_ANNOT);
        BITMAPINFO info{}; info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-band,1,32,BI_RGB};
        int sent=StretchDIBits(dc,(paperWidth-w)/2,(paperHeight-h)/2+y,w,band,0,0,w,band,
            FPDFBitmap_GetBuffer(bmp),&info,DIB_RGB_COLORS,SRCCOPY);
        FPDFBitmap_Destroy(bmp);
        if(sent==GDI_ERROR || sent==0) return false;
    }
    return true;
}

inline void print(HWND window, Document& doc, const std::wstring& title) {
    PRINTPAGERANGE range{1,static_cast<DWORD>(doc.pages())};
    PRINTDLGEXW dialog{sizeof(dialog)};
    dialog.hwndOwner=window; dialog.Flags=PD_RETURNDC|PD_NOSELECTION|PD_NOCURRENTPAGE|PD_USEDEVMODECOPIESANDCOLLATE;
    dialog.nStartPage=START_PAGE_GENERAL; dialog.nMinPage=1; dialog.nMaxPage=range.nToPage;
    dialog.nCopies=1; dialog.lpPageRanges=&range; dialog.nMaxPageRanges=1;
    auto result=PrintDlgExW(&dialog);
    if(SUCCEEDED(result) && dialog.dwResultAction==PD_RESULT_PRINT && dialog.hDC) {
        DOCINFOW info{sizeof(info)}; info.lpszDocName=title.c_str();
        bool started=StartDocW(dialog.hDC,&info)>0;
        bool ok=started;
        if(!(dialog.Flags & PD_PAGENUMS)) range={1,static_cast<DWORD>(doc.pages())};
        for(DWORD n=range.nFromPage;ok && n>=1 && n<=range.nToPage && n<=static_cast<DWORD>(doc.pages());++n) {
            auto page=FPDF_LoadPage(doc.get(),static_cast<int>(n-1));
            ok=page && StartPage(dialog.hDC)>0 && printPage(dialog.hDC,page) && EndPage(dialog.hDC)>0;
            if(page) FPDF_ClosePage(page);
        }
        if(started && !ok) AbortDoc(dialog.hDC);
        if(ok) ok=EndDoc(dialog.hDC)>0;
        if(!ok) MessageBoxW(window,L"The print job could not be completed.",L"VayuPDF",MB_ICONERROR);
    }
    if(dialog.hDC) DeleteDC(dialog.hDC);
    if(dialog.hDevMode) GlobalFree(dialog.hDevMode);
    if(dialog.hDevNames) GlobalFree(dialog.hDevNames);
}
}

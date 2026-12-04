#pragma once
#include "../search/text.hpp"
#include <fpdf_doc.h>
#include <shellapi.h>
namespace vayu {
inline int followLink(HWND owner,Document& doc,Text& page,Bounds b,int x,int y) {
    double px,py;
    if(!page.page || !FPDF_DeviceToPage(page.page,b.x,b.y,b.w,b.h,b.rotation,x,y,&px,&py)) return -1;
    auto link=FPDFLink_GetLinkAtPoint(page.page,px,py); if(!link) return -1;
    auto dest=FPDFLink_GetDest(doc.get(),link);
    auto action=FPDFLink_GetAction(link);
    if(!dest && action && FPDFAction_GetType(action)==PDFACTION_GOTO) dest=FPDFAction_GetDest(doc.get(),action);
    if(dest) return FPDFDest_GetDestPageIndex(doc.get(),dest);
    if(!action || FPDFAction_GetType(action)!=PDFACTION_URI) return -1;
    auto n=FPDFAction_GetURIPath(doc.get(),action,nullptr,0);if(n<2 || n>4096) return -1;
    std::string url(n,'\0');FPDFAction_GetURIPath(doc.get(),action,url.data(),n);
    if(url.back()!=0)return -1;url.pop_back();
    if(!url.starts_with("https://") && !url.starts_with("http://")) return -1;
    for(unsigned char c:url) if(c<=32 || c==127 || c=='\\' || c=='"') return -1;
    int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,url.data(),static_cast<int>(url.size()),nullptr,0);
    if(!length)return -1;
    std::wstring address(length,0);MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,url.data(),static_cast<int>(url.size()),address.data(),length);
    if(MessageBoxW(owner,(L"Open this address in your browser?\n\n"+address).c_str(),L"External link",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES)
        ShellExecuteW(owner,L"open",address.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
    return -1;
}
}

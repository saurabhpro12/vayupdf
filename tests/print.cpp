#include "../src/printing/print.hpp"
#include <filesystem>
int wmain(int argc,wchar_t** argv) {
    if(argc!=3) return 2;
    HDC dc=CreateDCW(L"WINSPOOL",L"Microsoft Print to PDF",nullptr,nullptr);
    if(!dc) return 77;
    FPDF_InitLibrary();
    int result=1;
    try {
        vayu::Document source(argv[1]);
        DOCINFOW info{sizeof(info)};info.lpszDocName=L"VayuPDF test";info.lpszOutput=argv[2];
        if(StartDocW(dc,&info)>0) {
            auto page=FPDF_LoadPage(source.get(),0);
            bool ok=page && StartPage(dc)>0 && vayu::printPage(dc,page) && EndPage(dc)>0;
            if(page) FPDF_ClosePage(page);
            if(!ok) AbortDoc(dc);
            else if(EndDoc(dc)>0) {
                vayu::Document printed(argv[2]);auto output=FPDF_LoadPage(printed.get(),0);
                auto bmp=FPDFBitmap_Create(100,100,0);
                if(bmp && output) {
                    FPDFBitmap_FillRect(bmp,0,0,100,100,0xffffffff);
                    FPDF_RenderPageBitmap(bmp,output,0,0,100,100,0,0);
                    auto ptr=static_cast<unsigned char*>(FPDFBitmap_GetBuffer(bmp));
                    if(printed.pages()==1 && ptr[50*FPDFBitmap_GetStride(bmp)+50*4]<32) result=0;
                }
                if(bmp) FPDFBitmap_Destroy(bmp);
                if(output) FPDF_ClosePage(output);
            }
        }
    } catch(...) {result=1;}
    FPDF_DestroyLibrary();DeleteDC(dc);return result;
}

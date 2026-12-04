#include "../src/search/text.hpp"
#include <psapi.h>
#include <chrono>
#include <iostream>
using Clock=std::chrono::steady_clock;
static double ms(Clock::time_point a,Clock::time_point b) {return std::chrono::duration<double,std::milli>(b-a).count();}
static SIZE_T memory(bool peak=false) {
    PROCESS_MEMORY_COUNTERS info{sizeof(info)};
    if(!GetProcessMemoryInfo(GetCurrentProcess(),&info,sizeof(info)))return 0;
    return peak?info.PeakWorkingSetSize:info.WorkingSetSize;
}
int wmain(int argc,wchar_t** argv) {
    if(argc!=2)return 2;
    FPDF_InitLibrary();
    auto start=Clock::now();
    double openMs=0,renderMs=0,searchMs=0;int pages=0,found=0;
    try {
        vayu::Document doc(argv[1]);auto opened=Clock::now();openMs=ms(start,opened);pages=doc.pages();
        auto page=FPDF_LoadPage(doc.get(),0);auto bitmap=FPDFBitmap_Create(768,1024,0);
        if(!page || !bitmap)return 2;
        FPDFBitmap_FillRect(bitmap,0,0,768,1024,0xffffffff);
        FPDF_RenderPageBitmap(bitmap,page,0,0,768,1024,0,FPDF_ANNOT);
        FPDFBitmap_Destroy(bitmap);FPDF_ClosePage(page);
        auto rendered=Clock::now();renderMs=ms(opened,rendered);
        for(int i=0;i<pages;++i) {
            vayu::Text text(doc,i);
            if(!text.text)continue;
            auto handle=FPDFText_FindStart(text.text,reinterpret_cast<FPDF_WIDESTRING>(L"test"),0,0);
            if(handle) {while(FPDFText_FindNext(handle))++found;FPDFText_FindClose(handle);}
        }
        searchMs=ms(rendered,Clock::now());
    } catch(...) {return 1;}
    FPDF_DestroyLibrary();
    std::cout<<"{\"bytes\":"<<std::filesystem::file_size(argv[1])<<",\"pages\":"<<pages
        <<",\"openMs\":"<<openMs<<",\"firstPageRenderMs\":"<<renderMs<<",\"searchMs\":"<<searchMs
        <<",\"matchCount\":"<<found<<",\"peakWorkingSetBytes\":"<<memory(true)<<",\"afterCloseBytes\":"<<memory()<<"}\n";
}

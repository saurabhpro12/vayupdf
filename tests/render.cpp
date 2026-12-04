#include "../src/pdf/document.hpp"
int wmain(int argc,wchar_t** argv) {
    if(argc<2 || argc>3) return 2;
    int expected=argc==3 ? _wtoi(argv[2]) : 1;
    FPDF_InitLibrary();
    int result=1;
    try {
        vayu::Document doc(argv[1]);
        auto page=FPDF_LoadPage(doc.get(),expected-1);
        auto bitmap=FPDFBitmap_Create(64,64,0);
        if(page && bitmap && doc.pages()==expected) {
            FPDFBitmap_FillRect(bitmap,0,0,64,64,0xffffffff);
            FPDF_RenderPageBitmap(bitmap,page,0,0,64,64,0,0);
            auto pixels=static_cast<unsigned char*>(FPDFBitmap_GetBuffer(bitmap));
            auto stride=FPDFBitmap_GetStride(bitmap);
            if(pixels[32*stride+32*4]==0 && pixels[0]==255) result=0;
        }
        if(bitmap) FPDFBitmap_Destroy(bitmap);
        if(page) FPDF_ClosePage(page);
    } catch (...) { result=2; }
    FPDF_DestroyLibrary();
    return result;
}

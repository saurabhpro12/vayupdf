#include "../src/pdf/document.hpp"
int wmain(int argc,wchar_t** argv) {
    if(argc!=2) return 2;
    FPDF_InitLibrary();
    int result=1;
    try {
        vayu::Document doc(argv[1]);
        auto page=FPDF_LoadPage(doc.get(),0);
        auto bitmap=FPDFBitmap_Create(64,64,0);
        if(page && bitmap && doc.pages()==1) {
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

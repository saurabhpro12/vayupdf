#include "../src/search/text.hpp"
#include <filesystem>
#include <stdexcept>
int wmain(int argc,wchar_t** argv) {
    if(argc!=2) return 2;
    std::filesystem::path root=argv[1];
    FPDF_InitLibrary();
    int result=0;
    try {
        for(auto name:{L"empty.pdf",L"invalid.pdf",L"truncated.pdf"}) {
            bool refused=false;
            try {vayu::Document bad(root/name);}catch(const std::runtime_error&){refused=true;}
            if(!refused) throw std::runtime_error("Accepted invalid file");
        }
        for(auto pass:{"","incorrect"}) {
            bool refused=false;
            try {vayu::Document locked(root/L"protected.pdf",pass);}catch(const vayu::PasswordRequired&){refused=true;}
            if(!refused) throw std::runtime_error("Accepted incorrect password");
        }
        vayu::Document protectedDoc(root/L"protected.pdf","reader");
        vayu::Text text(protectedDoc,0);
        auto query=reinterpret_cast<FPDF_WIDESTRING>(L"test");
        for(int flags:{0,static_cast<int>(FPDF_MATCHCASE)}) {
            auto handle=FPDFText_FindStart(text.text,query,flags,0);
            if(!handle) throw std::runtime_error("No search handle");
            int matches=0;while(FPDFText_FindNext(handle)) ++matches;
            FPDFText_FindClose(handle);
            if(matches!=(flags?1:2)) throw std::runtime_error("Search count mismatch");
        }
        vayu::Document mixed(root/L"mixed.pdf");
        FS_SIZEF first{},second{};
        if(mixed.pages()!=2 || !FPDF_GetPageSizeByIndexF(mixed.get(),0,&first) ||
            !FPDF_GetPageSizeByIndexF(mixed.get(),1,&second) || first.width!=256 || second.height!=200)
            throw std::runtime_error("Mixed page sizes");
        auto absolute=std::filesystem::absolute(root).wstring();
        auto longDir=std::filesystem::path(L"\\\\?\\"+absolute);
        for(int i=0;i<6;++i)longDir/=std::wstring(48,L'a');
        std::filesystem::create_directories(longDir);
        auto longFile=longDir/L"長い文書.pdf";
        std::filesystem::copy_file(root/L"text.pdf",longFile,std::filesystem::copy_options::overwrite_existing);
        {vayu::Document longDoc(longFile);if(longDoc.pages()!=1) throw std::runtime_error("Long path");}
        std::filesystem::remove(longFile);
        vayu::Document scan(root/L"scan.pdf");vayu::Text scanned(scan,0);
        if(!scanned.text || FPDFText_CountChars(scanned.text)!=0) throw std::runtime_error("Scan text mismatch");
        vayu::Document drawing(root/L"drawing.pdf");vayu::Text vector(drawing,0);
        if(!vector.page || FPDF_GetPageWidthF(vector.page)<19000) throw std::runtime_error("Drawing size mismatch");
    } catch(...) {result=1;}
    FPDF_DestroyLibrary();return result;
}

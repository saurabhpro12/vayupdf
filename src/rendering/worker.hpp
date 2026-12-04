#pragma once
#include "../pdf/document.hpp"
#include <array>
#include <fpdf_text.h>
#include <fpdf_progressive.h>
#include <sddl.h>
#include <type_traits>
#include <algorithm>
#include <cwchar>
#include <string>
#include <utility>
#include <vector>
#include <io.h>
#include <fcntl.h>

namespace vayu {
class Handle {
    HANDLE h_=nullptr;
public:
    Handle()=default;
    explicit Handle(HANDLE h):h_(h){}
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
    Handle(Handle&& other) noexcept:h_(std::exchange(other.h_,nullptr)) {}
    Handle& operator=(Handle&& other) noexcept { std::swap(h_,other.h_);return *this; }
    ~Handle(){if(h_ && h_!=INVALID_HANDLE_VALUE) CloseHandle(h_);}
    HANDLE get() const {return h_;}
};
struct TileRequest { int page,width,height,x,y,rotation;
    int search=0,start=0; };
struct TilePacket {
    TileRequest request;
    int valid;
    volatile LONG cancel;
    char unlock[4097];
    wchar_t query[1025];
    int count;
    struct Match {int start,length;};
    Match matches[1024];
    unsigned char pixels[256*256*4];
};
class Mapping {
    TilePacket* ptr_;
public:
    explicit Mapping(HANDLE section):ptr_(static_cast<TilePacket*>(MapViewOfFile(section,FILE_MAP_ALL_ACCESS,0,0,sizeof(TilePacket)))){}
    Mapping(const Mapping&)=delete;
    ~Mapping(){if(ptr_) UnmapViewOfFile(ptr_);}
    TilePacket* get() const{return ptr_;}
};
inline bool validRequest(const TileRequest& q,int pages) {
    return q.page>=0 && q.page<pages && q.width>0 && q.width<=1000000 && q.height>0 && q.height<=1000000 &&
        q.x>=0 && q.x<q.width && q.y>=0 && q.y<q.height && q.rotation>=0 && q.rotation<4;
}
inline FPDF_BOOL shouldPause(IFSDK_PAUSE* pause) {
    auto packet=static_cast<TilePacket*>(pause->user);return InterlockedCompareExchange(&packet->cancel,0,0)!=0;
}
inline int runTileWorker(HANDLE file,HANDLE section,HANDLE incoming,HANDLE outgoing) {
    Handle mappingHandle(section),in(incoming),out(outgoing);
    Mapping mapping(section);
    if(!mapping.get()) return 2;
    int fd=_open_osfhandle(reinterpret_cast<intptr_t>(file),_O_RDONLY|_O_BINARY);
    if(fd<0) return 2;
    FILE* stream=_fdopen(fd,"rb");
    if(!stream){_close(fd);return 2;}
    FPDF_InitLibrary();
    int code=0;
    try {
        auto packet=mapping.get();
        packet->unlock[4096]=0;
        Document doc(stream,packet->unlock[0]?packet->unlock:nullptr);
        SecureZeroMemory(packet->unlock,sizeof(packet->unlock));
        int previous=-1;
        using Page=std::unique_ptr<std::remove_pointer_t<FPDF_PAGE>,decltype(&FPDF_ClosePage)>;
        Page page(nullptr,FPDF_ClosePage);
        while(WaitForSingleObject(incoming,INFINITE)==WAIT_OBJECT_0) {
            auto packet=mapping.get();auto q=packet->request;packet->valid=0;
            if(q.search && q.page>=0 && q.page<doc.pages() && q.start>=0) {
                if(previous!=q.page || !page) {page.reset(FPDF_LoadPage(doc.get(),q.page));previous=q.page;}
                packet->count=0;packet->query[1024]=0;
                auto text=page?FPDFText_LoadPage(page.get()):nullptr;
                auto search=text?FPDFText_FindStart(text,reinterpret_cast<FPDF_WIDESTRING>(packet->query),q.search==2?FPDF_MATCHCASE:0,q.start):nullptr;
                if(search) {
                    while(packet->count<1024 && !InterlockedCompareExchange(&packet->cancel,0,0) && FPDFText_FindNext(search)) packet->matches[packet->count++]={FPDFText_GetSchResultIndex(search),FPDFText_GetSchCount(search)};
                    FPDFText_FindClose(search);
                }
                if(text) FPDFText_ClosePage(text);
                packet->valid=1;
            } else if(validRequest(q,doc.pages())) {
                if(previous!=q.page || !page) {page.reset(FPDF_LoadPage(doc.get(),q.page));previous=q.page;}
                int w=std::min(256,q.width-q.x),h=std::min(256,q.height-q.y);
                auto bitmap=FPDFBitmap_CreateEx(w,h,FPDFBitmap_BGRx,packet->pixels,w*4);
                if(bitmap) {
                    FPDFBitmap_FillRect(bitmap,0,0,w,h,0xffffffff);
                    if(page) {
                        IFSDK_PAUSE pause{1,shouldPause,packet};
                        int status=FPDF_RenderPageBitmap_Start(bitmap,page.get(),-q.x,-q.y,q.width,q.height,q.rotation,FPDF_ANNOT,&pause);
                        while(status==FPDF_RENDER_TOBECONTINUED && !shouldPause(&pause)) status=FPDF_RenderPage_Continue(page.get(),&pause);
                        FPDF_RenderPage_Close(page.get());packet->valid=status==FPDF_RENDER_DONE;
                    }
                    FPDFBitmap_Destroy(bitmap);
                }
            }
            if(!SetEvent(outgoing)) break;
        }
    } catch(...) {SecureZeroMemory(mapping.get()->unlock,sizeof(mapping.get()->unlock));code=3;}
    FPDF_DestroyLibrary();return code;
}
inline bool lowerIntegrity(HANDLE process) {
    HANDLE raw=nullptr;
    if(!OpenProcessToken(process,TOKEN_ADJUST_DEFAULT|TOKEN_ADJUST_PRIVILEGES|TOKEN_QUERY,&raw)) return false;
    Handle token(raw);
    PSID sid=nullptr;
    if(!ConvertStringSidToSidW(L"S-1-16-4096",&sid)) return false;
    TOKEN_MANDATORY_LABEL label{{sid,SE_GROUP_INTEGRITY}};
    bool ok=AdjustTokenPrivileges(raw,TRUE,nullptr,0,nullptr,nullptr) &&
        SetTokenInformation(raw,TokenIntegrityLevel,&label,sizeof(label)+GetLengthSid(sid));
    LocalFree(sid);return ok;
}
class Worker {
    SECURITY_ATTRIBUTES inheritable_{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
    Handle section_{CreateFileMappingW(INVALID_HANDLE_VALUE,&inheritable_,PAGE_READWRITE,0,sizeof(TilePacket),nullptr)};
    Handle in_{CreateEventW(&inheritable_,FALSE,FALSE,nullptr)},out_{CreateEventW(&inheritable_,FALSE,FALSE,nullptr)};
    Mapping mapping_{section_.get()};
    Handle job_{CreateJobObjectW(nullptr,nullptr)},process_;
    bool busy_=false;
    TileRequest request_{};
public:
    Worker(const std::filesystem::path& path,const char* password=nullptr) {
        Handle file(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,&inheritable_,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
        if(file.get()==INVALID_HANDLE_VALUE || !mapping_.get() || !in_.get() || !out_.get() || !job_.get()) return;
        if(password && strcpy_s(mapping_.get()->unlock,password)!=0) return;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
        limit.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE|JOB_OBJECT_LIMIT_ACTIVE_PROCESS|JOB_OBJECT_LIMIT_PROCESS_MEMORY;
        limit.BasicLimitInformation.ActiveProcessLimit=1;limit.ProcessMemoryLimit=size_t(512)<<20;
        if(!SetInformationJobObject(job_.get(),JobObjectExtendedLimitInformation,&limit,sizeof(limit))) return;
        std::vector<wchar_t> exe(32768);
        if(!GetModuleFileNameW(nullptr,exe.data(),static_cast<DWORD>(exe.size()))) return;
        std::wstring command=L"\""+std::wstring(exe.data())+L"\" --tile-worker";
        std::array<HANDLE,4> inherited{file.get(),section_.get(),in_.get(),out_.get()};
        for(auto h:inherited) command+=L" "+std::to_wstring(reinterpret_cast<uintptr_t>(h));
        SIZE_T bytes=0;InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
        std::vector<unsigned char> storage(bytes);
        STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof(si);
        si.lpAttributeList=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if(!InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&bytes)) return;
        PROCESS_INFORMATION pi{};
        bool launched=UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,inherited.data(),sizeof(inherited),nullptr,nullptr) &&
            CreateProcessW(exe.data(),command.data(),nullptr,nullptr,TRUE,EXTENDED_STARTUPINFO_PRESENT|CREATE_SUSPENDED,nullptr,nullptr,&si.StartupInfo,&pi);
        DeleteProcThreadAttributeList(si.lpAttributeList);
        if(!launched) return;
        Handle thread(pi.hThread);process_=Handle(pi.hProcess);
        if(!lowerIntegrity(pi.hProcess) || !AssignProcessToJobObject(job_.get(),pi.hProcess) || ResumeThread(pi.hThread)==DWORD(-1)) TerminateProcess(pi.hProcess,1);
    }
    ~Worker() { if(job_.get()) TerminateJobObject(job_.get(),0);if(mapping_.get()) SecureZeroMemory(mapping_.get()->unlock,sizeof(mapping_.get()->unlock)); }
    bool live() const {return process_.get() && WaitForSingleObject(process_.get(),0)==WAIT_TIMEOUT;}
    bool busy() const{return busy_;}
    void cancel() {if(busy_) InterlockedExchange(&mapping_.get()->cancel,1);}
    void submit(TileRequest q) {
        if(busy_ || !live()) return;
        request_=q;InterlockedExchange(&mapping_.get()->cancel,0);mapping_.get()->request=q;mapping_.get()->valid=0;busy_=SetEvent(in_.get())!=FALSE;
    }
    void search(int page,const std::wstring& query,bool exact,int start) {
        if(busy_ || !live()) return;
        wcsncpy_s(mapping_.get()->query,query.c_str(),_TRUNCATE);
        submit({page,0,0,0,0,0,exact?2:1,start});
    }
    bool searching() const{return busy_ && request_.search;}
    bool results(std::vector<TilePacket::Match>& matches) {
        if(!searching() || WaitForSingleObject(out_.get(),0)!=WAIT_OBJECT_0) return false;
        busy_=false;int count=std::clamp(mapping_.get()->count,0,1024);
        for(int i=0;i<count;++i) {
            auto m=mapping_.get()->matches[i];
            if(m.start>=0 && m.length>0 && m.start<=INT_MAX-m.length) matches.push_back(m);
        }
        return true;
    }
    bool collect(TileRequest& q,std::vector<unsigned char>& data) {
        if(!busy_ || searching() || WaitForSingleObject(out_.get(),0)!=WAIT_OBJECT_0) return false;
        busy_=false;q=request_;
        if(!mapping_.get()->valid) return false;
        auto size=static_cast<size_t>(std::min(256,q.width-q.x))*std::min(256,q.height-q.y)*4;
        data.assign(mapping_.get()->pixels,mapping_.get()->pixels+size);return true;
    }
};
}

#pragma once
#include <windows.h>
#include <shlobj.h>
#include <filesystem>
#include <string>
#include <vector>
namespace vayu {
class Preferences {
    std::filesystem::path path_,temp_;
public:
    Preferences() {
        std::vector<wchar_t> exe(32768);
        if(!GetModuleFileNameW(nullptr,exe.data(),static_cast<DWORD>(exe.size()))) return;
        auto dir=std::filesystem::path(exe.data()).parent_path();
        if(GetFileAttributesW((dir/L"portable.flag").c_str())==INVALID_FILE_ATTRIBUTES) {
            PWSTR raw=nullptr;
            if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&raw))) return;
            dir=std::filesystem::path(raw)/L"VayuPDF";CoTaskMemFree(raw);
        }
        std::error_code ec;std::filesystem::create_directories(dir,ec);
        path_=dir/L"reader.ini";temp_=dir/(L"reader."+std::to_wstring(GetCurrentProcessId())+L".tmp");
    }
    int number(const wchar_t* section,const wchar_t* key,int fallback) const {
        return static_cast<int>(GetPrivateProfileIntW(section,key,fallback,path_.c_str()));
    }
    std::wstring string(const wchar_t* section,const wchar_t* key) const {
        std::vector<wchar_t> data(32768);
        auto n=GetPrivateProfileStringW(section,key,L"",data.data(),static_cast<DWORD>(data.size()),path_.c_str());
        return {data.data(),n};
    }
    bool start() {
        if(path_.empty()) return false;
        HANDLE file=CreateFileW(temp_.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE) return false;
        WORD bom=0xfeff; DWORD bytes=0;
        bool ok=WriteFile(file,&bom,2,&bytes,nullptr) && bytes==2;CloseHandle(file);return ok;
    }
    bool put(const wchar_t* section,const wchar_t* key,const std::wstring& value) {
        return WritePrivateProfileStringW(section,key,value.c_str(),temp_.c_str())!=FALSE;
    }
    bool finish(bool success) {
        WritePrivateProfileStringW(nullptr,nullptr,nullptr,temp_.c_str());
        if(success && MoveFileExW(temp_.c_str(),path_.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) return true;
        DeleteFileW(temp_.c_str());return false;
    }
};
}

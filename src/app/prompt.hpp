#pragma once
#include <windows.h>
#include <array>
#include <string>
namespace vayu {
struct Prompt {
    const wchar_t* title;
    std::wstring value;
};
inline INT_PTR CALLBACK promptProc(HWND dialog,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_INITDIALOG) {
        auto data=reinterpret_cast<Prompt*>(lp);
        SetWindowLongPtrW(dialog,DWLP_USER,lp);
        SetWindowTextW(dialog,data->title);
        SetDlgItemTextW(dialog,201,data->value.c_str());
        SendDlgItemMessageW(dialog,201,EM_SETLIMITTEXT,1024,0);
        return TRUE;
    }
    if(msg==WM_COMMAND && (LOWORD(wp)==IDOK || LOWORD(wp)==IDCANCEL)) {
        auto data=reinterpret_cast<Prompt*>(GetWindowLongPtrW(dialog,DWLP_USER));
        if(LOWORD(wp)==IDOK) {
            std::array<wchar_t,1025> buffer{};
            GetDlgItemTextW(dialog,201,buffer.data(),static_cast<int>(buffer.size()));
            data->value=buffer.data();
            SecureZeroMemory(buffer.data(),sizeof(buffer));
        }
        EndDialog(dialog,LOWORD(wp)); return TRUE;
    }
    return FALSE;
}
inline bool prompt(HWND owner,Prompt& data,bool secret=false) {
    return DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(secret?102:101),owner,promptProc,
        reinterpret_cast<LPARAM>(&data))==IDOK;
}
}

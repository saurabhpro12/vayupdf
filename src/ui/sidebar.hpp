#pragma once
#include "../pdf/document.hpp"
#include <fpdf_doc.h>
#include <commctrl.h>
#include <string>
#include <vector>

namespace vayu {
class Sidebar {
    TileCache thumbnails_;
    HWND combo_{},pages_{},tree_{};
    Document* current_=nullptr;
    bool shown_=false,outline_=false;
    void populate(HTREEITEM parent,FPDF_BOOKMARK bookmark) {
        auto child=FPDFBookmark_GetFirstChild(current_->get(),bookmark);
        // Sibling cycles in malformed outlines must not hang the UI.
        std::vector<FPDF_BOOKMARK> seen;
        while(child && seen.size()<4096) {
            if(std::find(seen.begin(),seen.end(),child)!=seen.end()) break;
            seen.push_back(child);
            auto bytes=FPDFBookmark_GetTitle(child,nullptr,0);
            std::wstring title=L"(Untitled)";
            if(bytes>=2 && bytes<=65536) {
                title.resize(bytes/2);
                FPDFBookmark_GetTitle(child,title.data(),bytes);
            }
            TVINSERTSTRUCTW node{};node.hParent=parent;node.hInsertAfter=TVI_LAST;
            node.item.mask=TVIF_TEXT|TVIF_PARAM|TVIF_CHILDREN;node.item.pszText=title.data();
            node.item.lParam=reinterpret_cast<LPARAM>(child);
            node.item.cChildren=FPDFBookmark_GetFirstChild(current_->get(),child)?1:0;
            TreeView_InsertItem(tree_,&node);
            child=FPDFBookmark_GetNextSibling(current_->get(),child);
        }
    }
public:
    void thumbnailLimit(size_t n){thumbnails_.limit(n);}
    void forget(Document* doc){thumbnails_.forget(doc);}
    static constexpr int comboId=310,pageId=311;
    int width=164;
    void create(HWND window) {
        auto instance=GetModuleHandleW(nullptr);
        combo_=CreateWindowW(WC_COMBOBOXW,L"",WS_CHILD|WS_TABSTOP|CBS_DROPDOWNLIST,0,0,0,0,
            window,(HMENU)comboId,instance,nullptr);
        SendMessageW(combo_,CB_ADDSTRING,0,(LPARAM)L"Pages");SendMessageW(combo_,CB_ADDSTRING,0,(LPARAM)L"Outline / bookmarks");
        SendMessageW(combo_,CB_SETCURSEL,0,0);
        pages_=CreateWindowW(L"LISTBOX",L"",WS_CHILD|WS_TABSTOP|WS_VSCROLL|LBS_OWNERDRAWFIXED|LBS_NODATA|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,
            0,0,0,0,window,(HMENU)pageId,instance,nullptr);
        tree_=CreateWindowW(WC_TREEVIEWW,L"",WS_CHILD|WS_TABSTOP|TVS_HASBUTTONS|TVS_LINESATROOT|TVS_SHOWSELALWAYS,
            0,0,0,0,window,nullptr,instance,nullptr);
        for(auto h:{combo_,pages_,tree_}) SendMessageW(h,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE);
    }
    int inset() const{return shown_?width+4:0;}
    void toggle(){shown_=!shown_;}
    void resize(int top,int bottom) {
        MoveWindow(combo_,0,top,width,100,TRUE);
        for(auto h:{pages_,tree_}) MoveWindow(h,0,top+26,width,std::max(0,bottom-top-26),TRUE);
        ShowWindow(combo_,shown_?SW_SHOW:SW_HIDE);ShowWindow(pages_,shown_&&!outline_?SW_SHOW:SW_HIDE);
        ShowWindow(tree_,shown_&&outline_?SW_SHOW:SW_HIDE);
    }
    void selectView(){outline_=SendMessageW(combo_,CB_GETCURSEL,0,0)==1;current_=nullptr;}
    void document(Document* doc,int page) {
        if(doc!=current_) {
            current_=doc; TreeView_DeleteAllItems(tree_);SendMessageW(pages_,LB_SETCOUNT,doc?doc->pages():0,0);
            if(doc && outline_ && shown_) populate(TVI_ROOT,nullptr);
        }
        if(shown_&&!outline_) SendMessageW(pages_,LB_SETCURSEL,page,0);
    }
    int selected() const{return static_cast<int>(SendMessageW(pages_,LB_GETCURSEL,0,0));}
    int notify(const NMHDR* header) {
        if(header->hwndFrom!=tree_ || !current_) return -1;
        auto change=reinterpret_cast<const NMTREEVIEWW*>(header);
        if(header->code==TVN_ITEMEXPANDINGW && change->action==TVE_EXPAND && !TreeView_GetChild(tree_,change->itemNew.hItem))
            populate(change->itemNew.hItem,reinterpret_cast<FPDF_BOOKMARK>(change->itemNew.lParam));
        if(header->code==TVN_SELCHANGEDW) {
            auto bookmark=reinterpret_cast<FPDF_BOOKMARK>(change->itemNew.lParam);
            auto dest=FPDFBookmark_GetDest(current_->get(),bookmark);
            if(!dest) {
                auto action=FPDFBookmark_GetAction(bookmark);
                if(action && FPDFAction_GetType(action)==PDFACTION_GOTO) dest=FPDFAction_GetDest(current_->get(),action);
            }
            if(dest) return FPDFDest_GetDestPageIndex(current_->get(),dest);
        }
        return -1;
    }
    void draw(DRAWITEMSTRUCT& item) {
        if(item.itemID==UINT(-1) || !current_) return;
        bool selected=item.itemState&ODS_SELECTED;auto r=item.rcItem;
        FillRect(item.hDC,&r,GetSysColorBrush(selected?COLOR_HIGHLIGHT:COLOR_WINDOW));
        SetBkMode(item.hDC,TRANSPARENT);SetTextColor(item.hDC,GetSysColor(selected?COLOR_HIGHLIGHTTEXT:COLOR_WINDOWTEXT));
        auto label=std::to_wstring(item.itemID+1);r.top=r.bottom-18;
        DrawTextW(item.hDC,label.c_str(),-1,&r,DT_CENTER|DT_SINGLELINE);
        FS_SIZEF size{};
        if(!FPDF_GetPageSizeByIndexF(current_->get(),static_cast<int>(item.itemID),&size))return;
        double w=size.width,h=size.height;
        if(w>0 && h>0 && std::isfinite(w) && std::isfinite(h)) {
            double scale=std::min(96/w,76/h);
            int tw=std::max(1,int(w*scale)),th=std::max(1,int(h*scale));
            TileKey key{current_,static_cast<int>(item.itemID),tw,th,0,0,0};
            auto pixels=thumbnails_.lookup(key);
            if(!pixels) {
                auto page=FPDF_LoadPage(current_->get(),static_cast<int>(item.itemID));if(!page)return;
                std::vector<unsigned char> data(static_cast<size_t>(tw)*th*4,255);
                auto bmp=FPDFBitmap_CreateEx(tw,th,FPDFBitmap_BGRx,data.data(),tw*4);
                if(bmp) {FPDF_RenderPageBitmap(bmp,page,0,0,tw,th,0,FPDF_ANNOT);FPDFBitmap_Destroy(bmp);}
                FPDF_ClosePage(page);
                if(!bmp)return;
                thumbnails_.put(key,std::move(data));pixels=thumbnails_.lookup(key);
            }
            if(pixels) {
                BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),tw,-th,1,32,BI_RGB};
                SetDIBitsToDevice(item.hDC,(width-tw)/2,item.rcItem.top+2,tw,th,0,0,0,th,pixels,&info,DIB_RGB_COLORS);
            }
        }
    }
};
}

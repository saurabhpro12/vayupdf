#pragma once
#include <windows.h>
#include <d2d1.h>
#include <wrl/client.h>
namespace vayu {
class Composition {
    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> target_;
    bool unavailable_=false;
public:
    bool tile(HDC dc,int x,int y,int width,int height,const unsigned char* pixels) {
        if(unavailable_)return false;
        if(!factory_ && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory_.GetAddressOf()))) {
            unavailable_=true;return false;
        }
        if(!target_) {
            auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_HARDWARE,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
            if(FAILED(factory_->CreateDCRenderTarget(&props,target_.GetAddressOf()))) {unavailable_=true;return false;}
        }
        RECT dest{x,y,x+width,y+height};
        if(FAILED(target_->BindDC(dc,&dest)))return false;
        Microsoft::WRL::ComPtr<ID2D1Bitmap> bitmap;
        auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
        if(FAILED(target_->CreateBitmap(D2D1::SizeU(width,height),pixels,width*4,props,bitmap.GetAddressOf())))return false;
        target_->BeginDraw();target_->DrawBitmap(bitmap.Get());
        auto result=target_->EndDraw();
        if(result==D2DERR_RECREATE_TARGET)target_.Reset();
        return SUCCEEDED(result);
    }
};
}

#pragma once
#include "engine/WidgetRender.h"
#include <d2d1_1.h>
#include <d3d11.h>
#include <wrl/client.h>

namespace argos {

class WidgetGpu {
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D11Device> device;
    Ptr<ID3D11DeviceContext> immediate;
    Ptr<ID3D11Texture2D> color, staging;
    Ptr<ID2D1DeviceContext> target;
    UINT width = 0, height = 0;

    bool Init(ID2D1Factory* factory) {
        if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
                &device, nullptr, &immediate))) return false;

        Ptr<IDXGIDevice> dxgi;
        Ptr<IDXGIAdapter> adapter;
        Ptr<IDXGIAdapter1> adapter1;
        DXGI_ADAPTER_DESC1 desc{};
        Ptr<ID2D1Factory1> factory1;
        Ptr<ID2D1Device> d2d;
        return SUCCEEDED(device.As(&dxgi)) &&
               SUCCEEDED(dxgi->GetAdapter(&adapter)) &&
               SUCCEEDED(adapter.As(&adapter1)) &&
               SUCCEEDED(adapter1->GetDesc1(&desc)) &&
               !(desc.Flags & (DXGI_ADAPTER_FLAG_SOFTWARE | DXGI_ADAPTER_FLAG_REMOTE)) &&
               SUCCEEDED(factory->QueryInterface(IID_PPV_ARGS(&factory1))) &&
               SUCCEEDED(factory1->CreateDevice(dxgi.Get(), &d2d)) &&
               SUCCEEDED(d2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &target));
    }

public:
    ID2D1RenderTarget* Target() const { return target.Get(); }

    // On failure the owner discards the whole device and its resources.
    bool Resize(ID2D1Factory* factory, UINT w, UINT h, float dpi) {
        if (!device && !Init(factory)) return false;
        target->SetDpi(dpi, dpi);
        if (width == w && height == h) return true;
        target->SetTarget(nullptr);
        color.Reset();
        staging.Reset();
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = w;
        desc.Height = h;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, &color))) return false;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, &staging))) return false;

        Ptr<IDXGISurface> surface;
        Ptr<ID2D1Bitmap1> bitmap;
        auto props = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(desc.Format, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi);
        if (FAILED(color.As(&surface)) ||
            FAILED(target->CreateBitmapFromDxgiSurface(surface.Get(), &props, &bitmap))) return false;
        target->SetTarget(bitmap.Get());
        width = w;
        height = h;
        return true;
    }

    bool Readback(void* dib) {
        immediate->CopyResource(staging.Get(), color.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(immediate->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
        bool copied = CopyRows(dib, mapped.pData, mapped.RowPitch, size_t(width) * 4, height);
        immediate->Unmap(staging.Get(), 0);
        return copied && SUCCEEDED(device->GetDeviceRemovedReason());
    }
};

}

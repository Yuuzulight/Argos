#include "Wallpaper.h"
#include <wincodec.h>
#include <wrl/client.h>

namespace argos::chroma {
Palette wallpaper() {
    using Microsoft::WRL::ComPtr;
    wchar_t path[MAX_PATH]{};
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> rgba;
    RGBA pixels[64*64];
    static_assert(sizeof(RGBA) == 4);
    if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0) && path[0] &&
        SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&factory))) &&
        SUCCEEDED(factory->CreateDecoderFromFilename(path, nullptr, GENERIC_READ,
                  WICDecodeMetadataCacheOnDemand, &decoder)) &&
        SUCCEEDED(decoder->GetFrame(0, &frame)) &&
        SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
        SUCCEEDED(scaler->Initialize(frame.Get(), 64, 64, WICBitmapInterpolationModeFant)) &&
        SUCCEEDED(factory->CreateFormatConverter(&rgba)) &&
        SUCCEEDED(rgba->Initialize(scaler.Get(), GUID_WICPixelFormat32bppRGBA,
                  WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) &&
        SUCCEEDED(rgba->CopyPixels(nullptr, 256, sizeof pixels, reinterpret_cast<BYTE*>(pixels)))) {
        return extract(pixels, 4096);
    }
    auto c = GetSysColor(COLOR_DESKTOP);
    return extract(nullptr, 0, {GetRValue(c), GetGValue(c), GetBValue(c)});
}
}

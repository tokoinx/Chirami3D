// Explorer asks for an icon here. On any error the file keeps its normal icon.
#include "chirami.h"
#include "chirami_core.h"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <thumbcache.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <wrl/implements.h>

using Microsoft::WRL::ComPtr;

namespace {

constexpr ULONGLONG maximumBytes = 300'000'000;

/// Decodes an image with Windows' own codecs. Large JPEGs are read directly at a reduced size.
ChiramiImage decode(IWICImagingFactory* factory, const uint8_t* data, size_t size, int side) {
    ChiramiImage image{};
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    UINT width = 0, height = 0;
    if (size > MAXDWORD || FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(data), static_cast<DWORD>(size))) ||
        FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&width, &height)) || !width || !height ||
        width > 32768 || height > 32768) return image;

    // The smallest size that is a half, a quarter… of the original and still large enough
    UINT smallWidth = width, smallHeight = height;
    while (std::max(smallWidth, smallHeight) / 2 >= static_cast<UINT>(side)) {
        smallWidth = std::max(1u, (smallWidth + 1) / 2);
        smallHeight = std::max(1u, (smallHeight + 1) / 2);
    }

    ComPtr<IWICBitmapSource> source = frame;
    ComPtr<IWICBitmapSourceTransform> transform;
    if (smallWidth != width && SUCCEEDED(frame.As(&transform))) {
        UINT w = smallWidth, h = smallHeight;
        WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
        if (SUCCEEDED(transform->GetClosestSize(&w, &h)) && w < width && w >= smallWidth && h >= smallHeight &&
            SUCCEEDED(transform->GetClosestPixelFormat(&format)) && format == GUID_WICPixelFormat24bppBGR) {
            UINT stride = (w * 3 + 3) & ~3u;
            std::vector<BYTE> pixels(size_t(stride) * h);
            ComPtr<IWICBitmap> bitmap;
            if (SUCCEEDED(transform->CopyPixels(nullptr, w, h, &format, WICBitmapTransformRotate0, stride, static_cast<UINT>(pixels.size()), pixels.data())) &&
                SUCCEEDED(factory->CreateBitmapFromMemory(w, h, format, stride, static_cast<UINT>(pixels.size()), pixels.data(), &bitmap))) {
                source = bitmap;
                width = w;
                height = h;
            }
        }
    }
    if (width != smallWidth || height != smallHeight) {
        ComPtr<IWICBitmapScaler> scaler;
        if (SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
            SUCCEEDED(scaler->Initialize(source.Get(), smallWidth, smallHeight, WICBitmapInterpolationModeFant))) source = scaler;
        else return image;
    }
    ComPtr<IWICBitmapSource> rgba;
    if (FAILED(WICConvertBitmapSource(GUID_WICPixelFormat32bppRGBA, source.Get(), &rgba))) return image;
    size_t length = size_t(smallWidth) * smallHeight * 4;
    std::unique_ptr<uint8_t, decltype(&std::free)> pixels(static_cast<uint8_t*>(std::malloc(length)), &std::free);
    if (!pixels || FAILED(rgba->CopyPixels(nullptr, smallWidth * 4, static_cast<UINT>(length), pixels.get()))) return image;
    image.rgba = pixels.release();
    image.width = static_cast<int>(smallWidth);
    image.height = static_cast<int>(smallHeight);
    return image;
}

class Thumbnail final : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                                            IInitializeWithStream, IThumbnailProvider> {
public:
    Thumbnail() { InterlockedIncrement(&g_objects); }
    ~Thumbnail() override { InterlockedDecrement(&g_objects); }

    IFACEMETHODIMP Initialize(IStream* source, DWORD) override {
        if (!source) return E_INVALIDARG;
        if (stream) return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);
        stream = source;
        return S_OK;
    }

    IFACEMETHODIMP GetThumbnail(UINT size, HBITMAP* bitmap, WTS_ALPHATYPE* alpha) override {
        if (!bitmap || !alpha) return E_POINTER;
        *bitmap = nullptr;
        *alpha = WTSAT_UNKNOWN;
        if (!stream) return E_UNEXPECTED;
        try {
            std::vector<BYTE> bytes;
            HRESULT hr = readAll(stream.Get(), maximumBytes, bytes);
            if (FAILED(hr)) return hr;
            ComPtr<IWICImagingFactory> factory;
            hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
            if (FAILED(hr)) return hr;
            int side = std::clamp(static_cast<int>(size), 16, 1024);
            ChiramiImage image = chirami_draw(bytes.data(), bytes.size(), side, [](const uint8_t* data, size_t length, int wanted, void* context) {
                try { return decode(static_cast<IWICImagingFactory*>(context), data, length, wanted); } catch (...) { return ChiramiImage{}; }
            }, factory.Get());
            if (!image.rgba) return E_FAIL;
            std::unique_ptr<uint8_t, decltype(&std::free)> owner(image.rgba, &std::free);

            BITMAPINFO info{};
            info.bmiHeader = {sizeof(BITMAPINFOHEADER), image.width, -image.height, 1, 32, BI_RGB};
            void* target = nullptr;
            HBITMAP result = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &target, nullptr, 0);
            if (!result) return E_OUTOFMEMORY;
            BYTE* to = static_cast<BYTE*>(target);
            for (size_t i = 0; i < size_t(image.width) * image.height * 4; i += 4) { // Explorer expects blue first, multiplied by alpha
                unsigned a = image.rgba[i + 3];
                to[i] = static_cast<BYTE>((image.rgba[i + 2] * a + 127) / 255);
                to[i + 1] = static_cast<BYTE>((image.rgba[i + 1] * a + 127) / 255);
                to[i + 2] = static_cast<BYTE>((image.rgba[i] * a + 127) / 255);
                to[i + 3] = static_cast<BYTE>(a);
            }
            *bitmap = result;
            *alpha = WTSAT_ARGB;
            return S_OK;
        } catch (const std::bad_alloc&) {
            return E_OUTOFMEMORY;
        } catch (...) {
            return E_FAIL;
        }
    }

private:
    ComPtr<IStream> stream;
};

} // namespace

HRESULT createThumbnail(REFIID iid, void** out) {
    auto object = Microsoft::WRL::Make<Thumbnail>();
    return object ? object.CopyTo(iid, out) : E_OUTOFMEMORY;
}

#include "chirami.h"

#include <new>
#include <wrl/client.h>

HINSTANCE g_module = nullptr;
long g_objects = 0;

std::wstring moduleFolder() {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(g_module, path.data(), static_cast<DWORD>(path.size())));
    return path.substr(0, path.find_last_of(L'\\'));
}

HRESULT readAll(IStream* stream, ULONGLONG limit, std::vector<BYTE>& bytes) {
    STATSTG info{};
    HRESULT hr = stream->Stat(&info, STATFLAG_NONAME);
    if (FAILED(hr)) return hr;
    if (info.cbSize.QuadPart > limit || info.cbSize.QuadPart > 0x7fffffff) return HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE);
    try { bytes.resize(static_cast<size_t>(info.cbSize.QuadPart)); } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
    stream->Seek({}, STREAM_SEEK_SET, nullptr);
    size_t done = 0;
    while (done < bytes.size()) {
        ULONG got = 0;
        hr = stream->Read(bytes.data() + done, static_cast<ULONG>(bytes.size() - done), &got);
        if (FAILED(hr)) return hr;
        if (got == 0) return HRESULT_FROM_WIN32(ERROR_HANDLE_EOF);
        done += got;
    }
    return S_OK;
}

HRESULT readFile(const std::wstring& path, std::vector<BYTE>& bytes) {
    Microsoft::WRL::ComPtr<IStream> stream;
    HRESULT hr = SHCreateStreamOnFileEx(path.c_str(), STGM_READ | STGM_SHARE_DENY_WRITE, 0, FALSE, nullptr, &stream);
    return FAILED(hr) ? hr : readAll(stream.Get(), 0x7fffffff, bytes);
}

namespace {

class Factory final : public IClassFactory {
public:
    explicit Factory(HRESULT (*create)(REFIID, void**)) : create(create) { InterlockedIncrement(&g_objects); }

    IFACEMETHODIMP QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        *out = iid == IID_IUnknown || iid == IID_IClassFactory ? static_cast<IClassFactory*>(this) : nullptr;
        if (!*out) return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    IFACEMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&references); }
    IFACEMETHODIMP_(ULONG) Release() override {
        long left = InterlockedDecrement(&references);
        if (!left) delete this;
        return left;
    }
    IFACEMETHODIMP CreateInstance(IUnknown* outer, REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        return outer ? CLASS_E_NOAGGREGATION : create(iid, out);
    }
    IFACEMETHODIMP LockServer(BOOL lock) override {
        lock ? InterlockedIncrement(&g_objects) : InterlockedDecrement(&g_objects);
        return S_OK;
    }

private:
    ~Factory() { InterlockedDecrement(&g_objects); }
    HRESULT (*create)(REFIID, void**);
    long references = 1;
};

} // namespace

BOOL APIENTRY DllMain(HINSTANCE module, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}

STDAPI DllGetClassObject(REFCLSID clsid, REFIID iid, void** out) {
    if (!out) return E_POINTER;
    *out = nullptr;
    auto create = clsid == CLSID_ChiramiThumbnail ? createThumbnail : clsid == CLSID_ChiramiPreview ? createPreview : nullptr;
    if (!create) return CLASS_E_CLASSNOTAVAILABLE;
    Factory* factory = new (std::nothrow) Factory(create);
    if (!factory) return E_OUTOFMEMORY;
    HRESULT hr = factory->QueryInterface(iid, out);
    factory->Release();
    return hr;
}

STDAPI DllCanUnloadNow() { return g_objects == 0 ? S_OK : S_FALSE; }

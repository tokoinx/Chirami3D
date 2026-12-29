// The preview pane: shows the same viewer page as the Mac version, inside a WebView2.
#include "chirami.h"

#include <WebView2.h>
#include <algorithm>
#include <cwctype>
#include <map>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include <wrl/event.h>
#include <wrl/implements.h>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {

constexpr wchar_t origin[] = L"https://chirami3d.invalid/"; // never resolves; every request is answered here
constexpr wchar_t windowClass[] = L"Chirami3DPreview";

/// The only files that the page may ask for, with their types.
const wchar_t* typeOf(const std::wstring& name) {
    static const std::map<std::wstring, const wchar_t*> files{
        {L"index.html", L"text/html; charset=utf-8"},
        {L"viewer.js", L"text/javascript; charset=utf-8"},
        {L"libs/draco/draco_decoder.js", L"text/javascript; charset=utf-8"},
        {L"libs/draco/draco_wasm_wrapper.js", L"text/javascript; charset=utf-8"},
        {L"libs/draco/draco_decoder.wasm", L"application/wasm"},
        {L"libs/basis/basis_transcoder.js", L"text/javascript; charset=utf-8"},
        {L"libs/basis/basis_transcoder.wasm", L"application/wasm"},
    };
    if (auto found = files.find(name); found != files.end()) return found->second;
    if (name.starts_with(L"locales/") && name.ends_with(L".json") &&
        std::all_of(name.begin() + 8, name.end() - 5, [](wchar_t c) { return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || c == L'-'; }))
        return L"application/json";
    return nullptr;
}

/// The first of the user's languages that has a translation.
std::wstring language() {
    ULONG count = 0, length = 0;
    GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, nullptr, &length);
    std::wstring list(length, L'\0');
    if (!length || !GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, list.data(), &length)) return L"en";
    for (const wchar_t* name = list.c_str(); *name; name += wcslen(name) + 1) {
        std::wstring full = name, code = full.substr(0, full.find(L'-'));
        if (code == L"zh") {
            bool traditional = full.find(L"Hant") != full.npos || full.ends_with(L"-TW") || full.ends_with(L"-HK") || full.ends_with(L"-MO");
            return traditional ? L"zh-Hant" : L"zh-Hans";
        }
        if (code == L"pt") return L"pt-BR";
        if (PathFileExistsW((moduleFolder() + L"\\viewer\\locales\\" + code + L".json").c_str())) return code;
    }
    return L"en";
}

std::wstring escaped(const std::wstring& text) {
    std::string bytes(WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), bytes.data(), static_cast<int>(bytes.size()), nullptr, nullptr);
    std::wstring out;
    for (unsigned char c : bytes) {
        if (c < 128 && (iswalnum(c) || c == '.' || c == '-' || c == '_')) { out += static_cast<wchar_t>(c); continue; }
        wchar_t code[4];
        swprintf_s(code, L"%%%02X", c);
        out += code;
    }
    return out;
}

class Preview final : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IInitializeWithStream,
                                                          IPreviewHandler, IPreviewHandlerVisuals, IOleWindow, IObjectWithSite> {
public:
    Preview() { InterlockedIncrement(&g_objects); }
    ~Preview() override { Unload(); InterlockedDecrement(&g_objects); }

    // IInitializeWithStream. The host runs with few rights and cannot open the file itself.
    IFACEMETHODIMP Initialize(IStream* source, DWORD) override {
        if (!source) return E_INVALIDARG;
        stream = source;
        return S_OK;
    }

    // IPreviewHandler
    IFACEMETHODIMP SetWindow(HWND owner, const RECT* rect) override {
        if (!owner || !rect) return E_INVALIDARG;
        parent = owner;
        area = *rect;
        if (window) SetParent(window, parent);
        place();
        return S_OK;
    }
    IFACEMETHODIMP SetRect(const RECT* rect) override {
        if (!rect) return E_INVALIDARG;
        area = *rect;
        place();
        return S_OK;
    }
    IFACEMETHODIMP DoPreview() override {
        if (!stream || !parent) return E_UNEXPECTED;
        if (window) return S_OK;
        try { return start(); } catch (...) { return E_FAIL; }
    }
    IFACEMETHODIMP Unload() override {
        ++session; // answers that arrive later are ignored
        if (controller) controller->Close();
        view.Reset();
        controller.Reset();
        environment.Reset();
        stream.Reset();
        model.Reset();
        if (window) DestroyWindow(window);
        window = nullptr;
        return S_OK;
    }
    IFACEMETHODIMP SetFocus() override {
        if (controller) controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        return controller ? S_OK : S_FALSE;
    }
    IFACEMETHODIMP QueryFocus(HWND* focus) override {
        if (!focus) return E_POINTER;
        *focus = GetFocus();
        return *focus ? S_OK : HRESULT_FROM_WIN32(GetLastError());
    }
    IFACEMETHODIMP TranslateAccelerator(MSG* key) override {
        ComPtr<IPreviewHandlerFrame> frame;
        return site && SUCCEEDED(site.As(&frame)) ? frame->TranslateAccelerator(key) : S_FALSE;
    }

    // IPreviewHandlerVisuals. The page follows light and dark mode by itself.
    IFACEMETHODIMP SetBackgroundColor(COLORREF color) override { background = color; return S_OK; }
    IFACEMETHODIMP SetFont(const LOGFONTW*) override { return S_OK; }
    IFACEMETHODIMP SetTextColor(COLORREF color) override { textColor = color; return S_OK; }

    // IOleWindow
    IFACEMETHODIMP GetWindow(HWND* out) override {
        if (!out) return E_POINTER;
        *out = parent;
        return parent ? S_OK : E_FAIL;
    }
    IFACEMETHODIMP ContextSensitiveHelp(BOOL) override { return E_NOTIMPL; }

    // IObjectWithSite
    IFACEMETHODIMP SetSite(IUnknown* newSite) override { site = newSite; return S_OK; }
    IFACEMETHODIMP GetSite(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        return site ? site.CopyTo(iid, out) : E_FAIL;
    }

private:
    HWND parent = nullptr, window = nullptr;
    RECT area{};
    COLORREF background = GetSysColor(COLOR_WINDOW), textColor = GetSysColor(COLOR_WINDOWTEXT);
    ComPtr<IStream> stream, model;
    ComPtr<IUnknown> site;
    ComPtr<ICoreWebView2Environment> environment;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> view;
    std::wstring message;
    unsigned session = 0;

    HRESULT start() {
        WNDCLASSW type{};
        type.lpfnWndProc = &Preview::handle;
        type.hInstance = g_module;
        type.lpszClassName = windowClass;
        type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        RegisterClassW(&type);
        window = CreateWindowExW(0, windowClass, nullptr, WS_CHILD | WS_CLIPCHILDREN | WS_VISIBLE, area.left, area.top,
                                 area.right - area.left, area.bottom - area.top, parent, nullptr, g_module, this);
        if (!window) return HRESULT_FROM_WIN32(GetLastError());

        std::wstring name = L"model.glb";
        STATSTG info{};
        if (SUCCEEDED(stream->Stat(&info, STATFLAG_DEFAULT)) && info.pwcsName) {
            name = PathFindFileNameW(info.pwcsName);
            CoTaskMemFree(info.pwcsName);
        }
        std::vector<BYTE> bytes;
        HRESULT hr = readAll(stream.Get(), 0x7fffffff, bytes);
        if (FAILED(hr)) return hr;
        static constexpr char fbx[] = "Kaydara FBX Binary";
        if (bytes.size() > sizeof(fbx) && !memcmp(bytes.data(), fbx, sizeof(fbx) - 1) && !PathMatchSpecW(name.c_str(), L"*.fbx")) name += L".fbx";
        model.Attach(SHCreateMemStream(bytes.data(), static_cast<UINT>(bytes.size())));
        if (!model) return E_OUTOFMEMORY;

        // The host may write only to this kind of folder
        PWSTR low = nullptr;
        hr = SHGetKnownFolderPath(FOLDERID_LocalAppDataLow, 0, nullptr, &low);
        if (FAILED(hr)) return hr;
        std::wstring folder = std::wstring(low) + L"\\Chirami3D";
        CoTaskMemFree(low);
        SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);

        std::wstring address = origin + (L"index.html?file=" + escaped(name) + L"&lang=" + language());
        ComPtr<Preview> self = this;
        unsigned now = session;
        hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, folder.c_str(), nullptr,
            Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>([self, now, address](HRESULT result, ICoreWebView2Environment* created) {
                if (now != self->session) return S_OK;
                if (FAILED(result) || !created) return self->say(result);
                self->environment = created;
                HRESULT next = created->CreateCoreWebView2Controller(self->window,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>([self, now, address](HRESULT result, ICoreWebView2Controller* created) {
                        if (now != self->session) { if (created) created->Close(); return S_OK; }
                        if (FAILED(result) || !created) return self->say(result);
                        return self->show(created, address);
                    }).Get());
                return FAILED(next) ? self->say(next) : S_OK;
            }).Get());
        if (FAILED(hr)) say(hr);
        return S_OK;
    }

    HRESULT show(ICoreWebView2Controller* created, const std::wstring& address) {
        controller = created;
        HRESULT hr = controller->get_CoreWebView2(&view);
        if (FAILED(hr)) return say(hr);

        ComPtr<ICoreWebView2Settings> settings;
        if (SUCCEEDED(view->get_Settings(&settings))) {
            settings->put_AreDefaultContextMenusEnabled(FALSE);
            settings->put_AreDevToolsEnabled(FALSE);
            settings->put_IsStatusBarEnabled(FALSE);
            settings->put_IsZoomControlEnabled(FALSE);
            settings->put_AreHostObjectsAllowed(FALSE);
            settings->put_IsWebMessageEnabled(FALSE);
        }
        Preview* self = this; // the view never outlives this object
        view->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        view->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
            [self](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args) { return self->answer(args); }).Get(), nullptr);
        view->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) {
                PWSTR uri = nullptr;
                if (FAILED(args->get_Uri(&uri)) || wcsncmp(uri, origin, wcslen(origin))) args->put_Cancel(TRUE);
                CoTaskMemFree(uri);
                return S_OK;
            }).Get(), nullptr);
        view->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) { return args->put_Handled(TRUE); }).Get(), nullptr);
        place();
        return view->Navigate(address.c_str());
    }

    /// Hands the page its own files and the one selected model. Everything else is refused.
    HRESULT answer(ICoreWebView2WebResourceRequestedEventArgs* args) {
        ComPtr<ICoreWebView2WebResourceRequest> request;
        PWSTR text = nullptr;
        if (FAILED(args->get_Request(&request)) || FAILED(request->get_Uri(&text))) return S_OK;
        std::wstring uri = text;
        CoTaskMemFree(text);
        if (uri.starts_with(L"blob:") || uri.starts_with(L"data:")) return S_OK; // made by the page itself

        const wchar_t* type = nullptr;
        ComPtr<IStream> body;
        if (uri.starts_with(origin)) {
            std::wstring name = uri.substr(wcslen(origin));
            name = name.substr(0, name.find_first_of(L"?#"));
            if (name == L"model/current" && model) {
                type = L"application/octet-stream";
                model->Clone(&body);
                if (body) body->Seek({}, STREAM_SEEK_SET, nullptr);
            } else if ((type = typeOf(name)) != nullptr) {
                std::replace(name.begin(), name.end(), L'/', L'\\');
                std::vector<BYTE> bytes;
                if (SUCCEEDED(readFile(moduleFolder() + L"\\viewer\\" + name, bytes)))
                    body.Attach(SHCreateMemStream(bytes.data(), static_cast<UINT>(bytes.size())));
            }
        }
        ComPtr<ICoreWebView2WebResourceResponse> response;
        std::wstring headers = body ? std::wstring(L"Cache-Control: no-store\r\nContent-Type: ") + type : L"";
        if (SUCCEEDED(environment->CreateWebResourceResponse(body.Get(), body ? 200 : 404, body ? L"OK" : L"Not Found", headers.c_str(), &response)))
            args->put_Response(response.Get());
        return S_OK;
    }

    HRESULT say(HRESULT error) {
        message = error == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)
            ? L"Chirami3D needs the Microsoft Edge WebView2 Runtime.\nhttps://developer.microsoft.com/microsoft-edge/webview2/"
            : L"Chirami3D could not start the preview.";
        wchar_t code[24];
        swprintf_s(code, L"\n(0x%08lX)", static_cast<unsigned long>(error));
        message += code;
        if (window) InvalidateRect(window, nullptr, TRUE);
        return S_OK;
    }

    void place() {
        if (!window) return;
        SetWindowPos(window, nullptr, area.left, area.top, area.right - area.left, area.bottom - area.top, SWP_NOZORDER | SWP_NOACTIVATE);
        if (controller) controller->put_Bounds({0, 0, area.right - area.left, area.bottom - area.top});
    }

    static LRESULT CALLBACK handle(HWND window, UINT type, WPARAM w, LPARAM l) {
        if (type == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        Preview* self = reinterpret_cast<Preview*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (type == WM_PAINT && self) {
            PAINTSTRUCT paint;
            HDC dc = BeginPaint(window, &paint);
            RECT rect;
            GetClientRect(window, &rect);
            HBRUSH brush = CreateSolidBrush(self->background);
            FillRect(dc, &rect, brush);
            DeleteObject(brush);
            if (!self->message.empty()) {
                SetBkMode(dc, TRANSPARENT);
                ::SetTextColor(dc, self->textColor);
                HGDIOBJ old = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
                InflateRect(&rect, -16, -16);
                DrawTextW(dc, self->message.c_str(), -1, &rect, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
                SelectObject(dc, old);
            }
            EndPaint(window, &paint);
            return 0;
        }
        return DefWindowProcW(window, type, w, l);
    }
};

} // namespace

HRESULT createPreview(REFIID iid, void** out) {
    auto object = Microsoft::WRL::Make<Preview>();
    return object ? object.CopyTo(iid, out) : E_OUTOFMEMORY;
}

#include "App.h"

#include <uiautomation.h>

namespace {
class FocusHandler : public IUIAutomationFocusChangedEventHandler {
public:
    FocusHandler(HWND w, UINT m) : window(w), message(m) {}
    void report(IUIAutomationElement *element) {
        BOOL password = FALSE;
        if (element) element->get_CachedIsPassword(&password);
        PostMessageW(window, message, WPARAM(password), 0);
    }
    HRESULT STDMETHODCALLTYPE HandleFocusChangedEvent(IUIAutomationElement *sender) override {
        report(sender);
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ULONG(InterlockedIncrement(&count)); }
    ULONG STDMETHODCALLTYPE Release() override {
        LONG left = InterlockedDecrement(&count);
        if (!left) delete this;
        return ULONG(left);
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
        if (id != __uuidof(IUnknown) && id != __uuidof(IUIAutomationFocusChangedEventHandler)) {
            *out = nullptr;
            return E_NOINTERFACE;
        }
        *out = static_cast<IUIAutomationFocusChangedEventHandler *>(this);
        AddRef();
        return S_OK;
    }

private:
    virtual ~FocusHandler() = default;
    LONG count = 1;
    HWND window;
    UINT message;
};
} // namespace

// An app has to say that a field is for a password, as ordinary Windows, web and Office fields do. A prompt that is
// only text, such as in a terminal, cannot be told apart.
void watchPasswordFields(HWND window, UINT message) {
    std::thread([=] { // UI Automation wants its handlers on a thread without windows
        check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), L"COM");
        ComPtr<IUIAutomation> automation;
        ComPtr<IUIAutomationCacheRequest> ask;
        ComPtr<IUIAutomationElement> focused;
        auto *handler = new FocusHandler(window, message);
        check(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation)), L"UI Automation");
        check(automation->CreateCacheRequest(&ask), L"UI Automation");
        check(ask->AddProperty(UIA_IsPasswordPropertyId), L"UI Automation");
        check(automation->AddFocusChangedEventHandler(ask.Get(), handler), L"UI Automation");
        if (SUCCEEDED(automation->GetFocusedElementBuildCache(ask.Get(), &focused))) handler->report(focused.Get());
        Sleep(INFINITE); // the handler works for as long as the app runs
    }).detach();
}

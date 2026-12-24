// UI Automation for cjui windows (Milestone 10, suite 0.275): screen readers such as Narrator and NVDA see each drawn
// control (every hit area of the last frame) as an element with a name, a kind and, for choices, whether it's chosen.
// Buttons and links can be pressed, choices selected and anything focused from the screen reader; keyboard focus moves
// and flash messages are announced. Child windows (text boxes, the WebView2 editor) are Windows' own and already
// accessible, so they appear beside these elements by themselves.
//
// The root provider is made the first time Windows asks (WM_GETOBJECT), so a PC without a screen reader pays nothing.
// UIAutomationCore.dll is loaded when needed; its functions are looked up by name, so no import library is needed.
#include "cjui/window.hpp"

#include <ole2.h>
#include <oleauto.h>
#include <uiautomation.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>

namespace cjui {

namespace {

struct UiaApi {
    HMODULE dll = nullptr;
    LRESULT(WINAPI* returnProvider)(HWND, WPARAM, LPARAM, IRawElementProviderSimple*) = nullptr;
    HRESULT(WINAPI* hostFromHwnd)(HWND, IRawElementProviderSimple**) = nullptr;
    HRESULT(WINAPI* raiseEvent)(IRawElementProviderSimple*, EVENTID) = nullptr;
    HRESULT(WINAPI* raiseStructure)(IRawElementProviderSimple*, StructureChangeType, int*, int) = nullptr;
    BOOL(WINAPI* listening)() = nullptr;
    HRESULT(WINAPI* disconnect)(IRawElementProviderSimple*) = nullptr;
    HRESULT(WINAPI* notify)(IRawElementProviderSimple*, int, int, BSTR, BSTR) = nullptr;   // Windows 10 1709+
    bool ok() const { return returnProvider && hostFromHwnd; }
};

const UiaApi& api() {
    static const UiaApi a = [] {
        UiaApi x;
        x.dll = LoadLibraryW(L"UIAutomationCore.dll");
        if (!x.dll) return x;
        auto get = [&](const char* n) { return reinterpret_cast<void*>(GetProcAddress(x.dll, n)); };
        x.returnProvider = reinterpret_cast<decltype(x.returnProvider)>(get("UiaReturnRawElementProvider"));
        x.hostFromHwnd = reinterpret_cast<decltype(x.hostFromHwnd)>(get("UiaHostProviderFromHwnd"));
        x.raiseEvent = reinterpret_cast<decltype(x.raiseEvent)>(get("UiaRaiseAutomationEvent"));
        x.raiseStructure = reinterpret_cast<decltype(x.raiseStructure)>(get("UiaRaiseStructureChangedEvent"));
        x.listening = reinterpret_cast<decltype(x.listening)>(get("UiaClientsAreListening"));
        x.disconnect = reinterpret_cast<decltype(x.disconnect)>(get("UiaDisconnectProvider"));
        x.notify = reinterpret_cast<decltype(x.notify)>(get("UiaRaiseNotificationEvent"));
        return x;
    }();
    return a;
}

bool listening() { return api().ok() && (!api().listening || api().listening()); }

// Not every MinGW header has these (Windows 10 1709+).
constexpr int kNotificationKindOther = 4;
constexpr int kNotificationProcessingMostRecent = 3;

long controlType(AccRole r) {
    switch (r) {
        case AccRole::Link: return UIA_HyperlinkControlTypeId;
        case AccRole::Radio: return UIA_RadioButtonControlTypeId;
        case AccRole::Tab: return UIA_TabItemControlTypeId;
        case AccRole::CheckBox: return UIA_CheckBoxControlTypeId;
        case AccRole::Slider: return UIA_SliderControlTypeId;
        case AccRole::ListItem: return UIA_ListItemControlTypeId;
        case AccRole::Edit: return UIA_EditControlTypeId;
        case AccRole::Text: return UIA_TextControlTypeId;
        default: return UIA_ButtonControlTypeId;
    }
}

int idHash(const std::string& id) {
    unsigned h = 2166136261u;
    for (unsigned char c : id) h = (h ^ c) * 16777619u;
    return (int)(h & 0x7fffffff);
}

void setBool(VARIANT* v, bool b) { v->vt = VT_BOOL; v->boolVal = b ? VARIANT_TRUE : VARIANT_FALSE; }
void setInt(VARIANT* v, long n) { v->vt = VT_I4; v->lVal = n; }
void setStr(VARIANT* v, const std::wstring& s) { v->vt = VT_BSTR; v->bstrVal = SysAllocStringLen(s.data(), (UINT)s.size()); }

}  // namespace

// The window's side, for the providers (a friend of AppWindow).
struct UiaAccess {
    static HWND hwnd(AppWindow* w) { return w->hwnd_; }
    // The areas a screen reader sees: focusable ones and any with a name, once each.
    static std::vector<const Hit*> exposed(AppWindow* w) {
        std::vector<const Hit*> out;
        std::unordered_map<std::string, bool> seen;
        for (const Hit& h : w->lastHits_) {
            if (h.id.empty() || h.id[0] == '#') continue;
            if (!h.focusable && h.name.empty()) continue;
            if (h.rect.w <= 0 || h.rect.h <= 0) continue;
            if (seen.count(h.id)) continue;
            seen[h.id] = true;
            out.push_back(&h);
        }
        // In the order the window draws them: the rail, the top bar, then the page and its panels, each top to bottom,
        // which reads better than one sweep across the whole window.
        return out;
    }
    static const Hit* find(AppWindow* w, const std::string& id) {
        for (auto it = w->lastHits_.rbegin(); it != w->lastHits_.rend(); ++it)
            if (it->id == id) return &*it;
        return nullptr;
    }
    // The area on the screen, in pixels.
    static UiaRect screenRect(AppWindow* w, const Hit& h) {
        Rect r = h.rect;
        if (h.clip.w < 1e5f) {   // the visible part only
            const float x0 = std::max(r.x, h.clip.x), y0 = std::max(r.y, h.clip.y);
            const float x1 = std::min(r.right(), h.clip.right()), y1 = std::min(r.bottom(), h.clip.bottom());
            r = {x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
        }
        if (h.inArea && w->lastZoomArea_.w > 0 && w->lastAreaZoom_ != 1.0f) {
            const Rect& a = w->lastZoomArea_;
            const float z = w->lastAreaZoom_;
            r = {a.x + (r.x - a.x) * z, a.y + (r.y - a.y) * z, r.w * z, r.h * z};
        }
        const float s = w->gfx_.dpiScale();
        POINT p{(LONG)std::lround(r.x * s), (LONG)std::lround(r.y * s)};
        ClientToScreen(w->hwnd_, &p);
        return {(double)p.x, (double)p.y, (double)std::lround(r.w * s), (double)std::lround(r.h * s)};
    }
    static bool offscreen(const Hit& h) {
        if (h.clip.w >= 1e5f) return false;
        return h.rect.bottom() <= h.clip.y || h.rect.y >= h.clip.bottom() || h.rect.right() <= h.clip.x || h.rect.x >= h.clip.right();
    }
    static std::string hitAtScreen(AppWindow* w, double sx, double sy) {
        POINT p{(LONG)sx, (LONG)sy};
        ScreenToClient(w->hwnd_, &p);
        const float s = w->gfx_.dpiScale();
        float x = p.x / s, y = p.y / s;
        w->mapPoint(x, y);
        return w->hitAt(x, y);
    }
    static bool hasFocus(AppWindow* w, const std::string& id) { return w->keyboardFocus_ && w->focus_ == id && GetFocus() == w->hwnd_; }
    static std::string focus(AppWindow* w) { return w->keyboardFocus_ ? w->focus_ : std::string(); }
    static void setFocus(AppWindow* w, const std::string& id) {
        if (GetFocus() != w->hwnd_) SetFocus(w->hwnd_);
        w->focus_ = id;
        w->keyboardFocus_ = true;
        w->invalidate();
    }
    static void invoke(AppWindow* w, const std::string& id) {
        const Hit* h = find(w, id);
        if (!h || !h->action) return;
        const std::function<void()> act = h->action;   // the hits may be rebuilt while it runs
        act();
        w->invalidate();
    }
};

class UiaRoot;

// A press from a screen reader, posted to the window so it runs from its own message loop.
constexpr UINT kUiaInvokeMsg = WM_APP + 0x3A1;
struct UiaJob { AppWindow* w; std::shared_ptr<bool> alive; std::string id; };

// One drawn control. It holds the window by its hit id, so it stays valid across frames; once the area is gone it
// answers "not available", as UI Automation expects.
class UiaElement final : public IRawElementProviderSimple, public IRawElementProviderFragment, public IInvokeProvider,
                         public ISelectionItemProvider, public IToggleProvider {
public:
    UiaElement(AppWindow* w, std::shared_ptr<bool> alive, UiaRoot* root, std::string id);
    ~UiaElement();
    const std::string& id() const { return id_; }

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override;
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG n = --refs_;
        if (!n) delete this;
        return n;
    }
    // IRawElementProviderSimple
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* o) override {
        *o = (ProviderOptions)(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID pattern, IUnknown** out) override;
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID prop, VARIANT* v) override;
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** out) override { *out = nullptr; return S_OK; }
    // IRawElementProviderFragment
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection dir, IRawElementProviderFragment** out) override;
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** out) override;
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* r) override;
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** out) override { *out = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetFocus() override;
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** out) override;
    // IInvokeProvider
    HRESULT STDMETHODCALLTYPE Invoke() override;
    // ISelectionItemProvider
    HRESULT STDMETHODCALLTYPE Select() override { return Invoke(); }
    HRESULT STDMETHODCALLTYPE AddToSelection() override { return Invoke(); }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override { return UIA_E_INVALIDOPERATION; }
    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* out) override;
    HRESULT STDMETHODCALLTYPE get_SelectionContainer(IRawElementProviderSimple** out) override { *out = nullptr; return S_OK; }
    // IToggleProvider
    HRESULT STDMETHODCALLTYPE Toggle() override { return Invoke(); }
    HRESULT STDMETHODCALLTYPE get_ToggleState(ToggleState* out) override;

private:
    const Hit* hit() const { return *alive_ ? UiaAccess::find(w_, id_) : nullptr; }
    std::atomic<ULONG> refs_{1};
    AppWindow* w_;
    std::shared_ptr<bool> alive_;
    UiaRoot* root_;
    std::string id_;
};

// The window itself: its children are the drawn controls.
class UiaRoot final : public IRawElementProviderSimple, public IRawElementProviderFragment, public IRawElementProviderFragmentRoot {
public:
    UiaRoot(AppWindow* w, std::shared_ptr<bool> alive) : w_(w), alive_(std::move(alive)) {}
    UiaElement* element(const std::string& id) { return new UiaElement(w_, alive_, this, id); }   // returned AddRef'd

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override {
        if (!out) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IRawElementProviderSimple)) *out = static_cast<IRawElementProviderSimple*>(this);
        else if (riid == __uuidof(IRawElementProviderFragment)) *out = static_cast<IRawElementProviderFragment*>(this);
        else if (riid == __uuidof(IRawElementProviderFragmentRoot)) *out = static_cast<IRawElementProviderFragmentRoot*>(this);
        else { *out = nullptr; return E_NOINTERFACE; }
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG n = --refs_;
        if (!n) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* o) override {
        *o = (ProviderOptions)(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID, IUnknown** out) override { *out = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID prop, VARIANT* v) override {
        v->vt = VT_EMPTY;
        if (prop == UIA_ProviderDescriptionPropertyId) setStr(v, L"NorthRay cjui");
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** out) override {
        *out = nullptr;
        if (!*alive_) return UIA_E_ELEMENTNOTAVAILABLE;
        return api().hostFromHwnd(UiaAccess::hwnd(w_), out);
    }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection dir, IRawElementProviderFragment** out) override {
        *out = nullptr;
        if (!*alive_) return UIA_E_ELEMENTNOTAVAILABLE;
        if (dir != NavigateDirection_FirstChild && dir != NavigateDirection_LastChild) return S_OK;
        const auto list = UiaAccess::exposed(w_);
        if (list.empty()) return S_OK;
        *out = element(dir == NavigateDirection_FirstChild ? list.front()->id : list.back()->id);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** out) override { *out = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* r) override { *r = {}; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** out) override { *out = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetFocus() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** out) override {
        *out = this;
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(double x, double y, IRawElementProviderFragment** out) override {
        *out = nullptr;
        if (!*alive_) return UIA_E_ELEMENTNOTAVAILABLE;
        const std::string id = UiaAccess::hitAtScreen(w_, x, y);
        if (!id.empty()) *out = element(id);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** out) override {
        *out = nullptr;
        if (!*alive_) return UIA_E_ELEMENTNOTAVAILABLE;
        const std::string id = UiaAccess::focus(w_);
        if (!id.empty() && UiaAccess::find(w_, id)) *out = element(id);
        return S_OK;
    }

private:
    std::atomic<ULONG> refs_{1};
    AppWindow* w_;
    std::shared_ptr<bool> alive_;
};

UiaElement::UiaElement(AppWindow* w, std::shared_ptr<bool> alive, UiaRoot* root, std::string id)
    : w_(w), alive_(std::move(alive)), root_(root), id_(std::move(id)) {
    root_->AddRef();
}
UiaElement::~UiaElement() { root_->Release(); }

HRESULT UiaElement::QueryInterface(REFIID riid, void** out) {
    if (!out) return E_POINTER;
    *out = nullptr;
    if (riid == __uuidof(IUnknown) || riid == __uuidof(IRawElementProviderSimple)) *out = static_cast<IRawElementProviderSimple*>(this);
    else if (riid == __uuidof(IRawElementProviderFragment)) *out = static_cast<IRawElementProviderFragment*>(this);
    else if (riid == __uuidof(IInvokeProvider)) *out = static_cast<IInvokeProvider*>(this);
    else if (riid == __uuidof(ISelectionItemProvider)) *out = static_cast<ISelectionItemProvider*>(this);
    else if (riid == __uuidof(IToggleProvider)) *out = static_cast<IToggleProvider*>(this);
    else return E_NOINTERFACE;
    AddRef();
    return S_OK;
}

HRESULT UiaElement::GetPatternProvider(PATTERNID pattern, IUnknown** out) {
    *out = nullptr;
    const Hit* h = hit();
    if (!h) return UIA_E_ELEMENTNOTAVAILABLE;
    const bool choice = h->role == AccRole::Radio || h->role == AccRole::Tab || h->role == AccRole::ListItem;
    if (pattern == UIA_InvokePatternId && h->action && !choice && h->role != AccRole::CheckBox) *out = static_cast<IInvokeProvider*>(this);
    else if (pattern == UIA_SelectionItemPatternId && choice) *out = static_cast<ISelectionItemProvider*>(this);
    else if (pattern == UIA_TogglePatternId && h->role == AccRole::CheckBox) *out = static_cast<IToggleProvider*>(this);
    if (*out) AddRef();
    return S_OK;
}

HRESULT UiaElement::GetPropertyValue(PROPERTYID prop, VARIANT* v) {
    v->vt = VT_EMPTY;
    const Hit* h = hit();
    if (!h) return UIA_E_ELEMENTNOTAVAILABLE;
    switch (prop) {
        case UIA_ControlTypePropertyId: setInt(v, controlType(h->role)); break;
        case UIA_NamePropertyId: if (!h->name.empty()) setStr(v, h->name); break;
        case UIA_AutomationIdPropertyId: setStr(v, std::wstring(h->id.begin(), h->id.end())); break;
        case UIA_ClassNamePropertyId: setStr(v, L"NorthRayControl"); break;
        case UIA_FrameworkIdPropertyId: setStr(v, L"cjui"); break;
        case UIA_IsKeyboardFocusablePropertyId: setBool(v, h->focusable); break;
        case UIA_HasKeyboardFocusPropertyId: setBool(v, UiaAccess::hasFocus(w_, id_)); break;
        case UIA_IsEnabledPropertyId: setBool(v, true); break;
        case UIA_IsControlElementPropertyId:
        case UIA_IsContentElementPropertyId: setBool(v, true); break;
        case UIA_IsOffscreenPropertyId: setBool(v, UiaAccess::offscreen(*h)); break;
        case UIA_ValueValuePropertyId: if (!h->value.empty()) setStr(v, h->value); break;
        case UIA_HelpTextPropertyId: if (!h->help.empty()) setStr(v, h->help); else if (!h->value.empty()) setStr(v, h->value); break;
        default: break;
    }
    return S_OK;
}

HRESULT UiaElement::Navigate(NavigateDirection dir, IRawElementProviderFragment** out) {
    *out = nullptr;
    if (!hit()) return UIA_E_ELEMENTNOTAVAILABLE;
    if (dir == NavigateDirection_Parent) {
        *out = root_;
        root_->AddRef();
        return S_OK;
    }
    if (dir != NavigateDirection_NextSibling && dir != NavigateDirection_PreviousSibling) return S_OK;
    const auto list = UiaAccess::exposed(w_);
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i]->id == id_) {
            if (dir == NavigateDirection_NextSibling && i + 1 < list.size()) *out = root_->element(list[i + 1]->id);
            if (dir == NavigateDirection_PreviousSibling && i > 0) *out = root_->element(list[i - 1]->id);
            break;
        }
    return S_OK;
}

HRESULT UiaElement::GetRuntimeId(SAFEARRAY** out) {
    int ids[2] = {UiaAppendRuntimeId, idHash(id_)};
    *out = SafeArrayCreateVector(VT_I4, 0, 2);
    if (!*out) return E_OUTOFMEMORY;
    for (LONG i = 0; i < 2; ++i) SafeArrayPutElement(*out, &i, &ids[i]);
    return S_OK;
}

HRESULT UiaElement::get_BoundingRectangle(UiaRect* r) {
    const Hit* h = hit();
    if (!h) return UIA_E_ELEMENTNOTAVAILABLE;
    *r = UiaAccess::screenRect(w_, *h);
    return S_OK;
}

HRESULT UiaElement::SetFocus() {
    if (!hit()) return UIA_E_ELEMENTNOTAVAILABLE;
    UiaAccess::setFocus(w_, id_);
    return S_OK;
}

HRESULT UiaElement::get_FragmentRoot(IRawElementProviderFragmentRoot** out) {
    *out = root_;
    root_->AddRef();
    return S_OK;
}

HRESULT UiaElement::Invoke() {
    const Hit* h = hit();
    if (!h) return UIA_E_ELEMENTNOTAVAILABLE;
    if (!h->action) return UIA_E_INVALIDOPERATION;
    // Run it from the window's own message loop, not inside the screen reader's call.
    auto* job = new UiaJob{w_, alive_, id_};
    if (!PostMessageW(UiaAccess::hwnd(w_), kUiaInvokeMsg, 0, reinterpret_cast<LPARAM>(job))) {
        delete job;
        UiaAccess::invoke(w_, id_);
    }
    return S_OK;
}

HRESULT UiaElement::get_IsSelected(BOOL* out) {
    const Hit* h = hit();
    if (!h) return UIA_E_ELEMENTNOTAVAILABLE;
    *out = h->selected == 1;
    return S_OK;
}

HRESULT UiaElement::get_ToggleState(ToggleState* out) {
    const Hit* h = hit();
    if (!h) return UIA_E_ELEMENTNOTAVAILABLE;
    *out = h->selected == 1 ? ToggleState_On : ToggleState_Off;
    return S_OK;
}

// ------------------------------------------------------------ the window's side

LRESULT AppWindow::uiaGetObject(WPARAM wp, LPARAM lp) {
    if ((long)lp != UiaRootObjectId || !api().ok()) return 0;
    if (!uiaRoot_) {
        uiaAlive_ = std::make_shared<bool>(true);
        uiaRoot_ = new UiaRoot(this, uiaAlive_);
    }
    return api().returnProvider(hwnd_, wp, lp, static_cast<IRawElementProviderSimple*>(static_cast<UiaRoot*>(uiaRoot_)));
}

void AppWindow::uiaFocusChanged() {
    if (!uiaRoot_ || !listening() || !api().raiseEvent) return;
    const std::string id = keyboardFocus_ ? focus_ : std::string();
    if (id.empty() || id == uiaFocusSent_ || !UiaAccess::find(this, id)) return;
    uiaFocusSent_ = id;
    UiaElement* e = static_cast<UiaRoot*>(uiaRoot_)->element(id);
    api().raiseEvent(e, UIA_AutomationFocusChangedEventId);
    e->Release();
}

void AppWindow::uiaAfterPaint() {
    {
        // A check for testing (suite 0.276): with NORTHRAY_ACCESSIBILITY_DUMP set to a file's path, each frame writes what a
        // screen reader is given (kind, name, chosen, help), in its order, to that file. Nothing when it isn't set.
        static const std::wstring dumpTo = [] {
            wchar_t buf[MAX_PATH] = {};
            const DWORD n = GetEnvironmentVariableW(L"NORTHRAY_ACCESSIBILITY_DUMP", buf, MAX_PATH);
            return n && n < MAX_PATH ? std::wstring(buf, n) : std::wstring();
        }();
        if (!dumpTo.empty()) {
            std::wstring out;
            for (const Hit* h : UiaAccess::exposed(this)) {
                out += std::to_wstring(controlType(h->role)) + L"\t" + std::wstring(h->id.begin(), h->id.end()) + L"\t" + h->name + L"\t" +
                       std::to_wstring(h->selected) + L"\t" + h->help + L"\n";
            }
            const int bytes = WideCharToMultiByte(CP_UTF8, 0, out.data(), (int)out.size(), nullptr, 0, nullptr, nullptr);
            std::string u8((size_t)bytes, '\0');
            WideCharToMultiByte(CP_UTF8, 0, out.data(), (int)out.size(), u8.data(), bytes, nullptr, nullptr);
            const HANDLE f = CreateFileW(dumpTo.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (f != INVALID_HANDLE_VALUE) {
                DWORD wrote = 0;
                WriteFile(f, u8.data(), (DWORD)u8.size(), &wrote, nullptr);
                CloseHandle(f);
            }
        }
    }
    if (!uiaRoot_ || !listening()) return;
    // A new page or panel: tell the screen reader the children changed (a cheap hash of the exposed ids).
    size_t shape = 1469598103934665603ull;
    for (const Hit* h : UiaAccess::exposed(this)) shape = (shape ^ std::hash<std::string>{}(h->id)) * 1099511628211ull;
    if (shape != uiaShape_) {
        uiaShape_ = shape;
        if (api().raiseStructure) {
            int rid[2] = {UiaAppendRuntimeId, 0};
            api().raiseStructure(static_cast<UiaRoot*>(uiaRoot_), StructureChangeType_ChildrenInvalidated, rid, 2);
        }
    }
    if (keyboardFocus_ && focus_ != uiaFocusSent_) uiaFocusChanged();
}

void AppWindow::announce(const std::wstring& text) {
    if (text.empty() || !uiaRoot_ || !listening() || !api().notify) return;
    BSTR t = SysAllocStringLen(text.data(), (UINT)text.size());
    BSTR a = SysAllocString(L"NorthRay.Message");
    api().notify(static_cast<UiaRoot*>(uiaRoot_), kNotificationKindOther, kNotificationProcessingMostRecent, t, a);
    SysFreeString(t);
    SysFreeString(a);
}

void AppWindow::uiaDestroy() {
    if (!uiaRoot_) return;
    *uiaAlive_ = false;
    if (api().ok()) api().returnProvider(hwnd_, 0, 0, nullptr);   // UI Automation lets go of the window's providers
    auto* root = static_cast<UiaRoot*>(uiaRoot_);
    if (api().disconnect) api().disconnect(root);
    root->Release();
    uiaRoot_ = nullptr;
}

// Says `text` to a screen reader from any window, such as a menu or a message box, which are separate windows without
// the app window's own elements (suite 0.276): Windows' host element for the window raises the notification.
void speak(HWND hwnd, const std::wstring& text) {
    if (!hwnd || text.empty() || !listening() || !api().notify) return;
    IRawElementProviderSimple* host = nullptr;
    if (FAILED(api().hostFromHwnd(hwnd, &host)) || !host) return;
    BSTR t = SysAllocStringLen(text.data(), (UINT)text.size());
    BSTR a = SysAllocString(L"NorthRay.Speak");
    api().notify(host, kNotificationKindOther, kNotificationProcessingMostRecent, t, a);
    SysFreeString(t);
    SysFreeString(a);
    host->Release();
}

// A press from a screen reader, run from the window's message loop (posted by UiaElement::Invoke).
bool uiaRunPosted(UINT msg, LPARAM lp) {
    if (msg != kUiaInvokeMsg) return false;
    auto* job = reinterpret_cast<UiaJob*>(lp);
    if (job && *job->alive) UiaAccess::invoke(job->w, job->id);
    delete job;
    return true;
}

}  // namespace cjui

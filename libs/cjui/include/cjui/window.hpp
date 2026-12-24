// Shared window base for every NorthRay app.
//
// An immediate-mode UI: each frame the app draws itself and registers "hits"
// (interactive regions) as it goes. Mouse and keyboard input are resolved
// against the hits from the previous frame, so a control's drawing and
// behaviour live in one place. The base handles DPI, theme, scrolling,
// keyboard focus (Tab, Enter, Space, Escape) and the window procedure.
#pragma once

#include "cjui/gfx.hpp"

#include <functional>
#include <memory>
#include <tuple>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace cjui {

// Slow ambient motion (twinkling stars): drawing code reads the frame's clock
// and asks for another frame. `ambientTime()` is seconds, or < 0 when the
// window shows no motion (Windows' animations are off); `wantAmbientFrame()`
// keeps the window redrawing gently (about 12 times a second) while visible.
double ambientTime();
void wantAmbientFrame();

struct Palette {
    Color paper, surface, sunken, ink, inkMuted, inkFaint, rule, ribbon, focus, live, demo;
    Color console, consoleInk, consoleMuted, consoleRule;  // a dark console look, the same in both themes
    bool dark = false;
};

// Mirrors shared/metadata/brand/tokens.json.
Palette makePalette(bool dark);
bool systemPrefersDark();
// A pop-up (a menu, a message box) fading in over about a tenth of a second as it's shown (suite 0.233), instead of
// appearing at once; at once when Windows' animation effects are off. Call in place of ShowWindow.
void showFadingIn(HWND popup, int showCommand = SW_SHOWNOACTIVATE);

// What a screen reader is told a clickable area is (UI Automation, Milestone 10, suite 0.275).
enum class AccRole { Button, Link, Radio, Tab, CheckBox, Slider, ListItem, Edit, Text };

struct Hit {
    std::string id;
    Rect rect;
    Rect clip;
    std::function<void()> action;
    bool focusable = true;
    bool inArea = false;   // registered inside the zoom area (its space, not the window's)
    // For screen readers (UI Automation): its name, what it is, and for a choice or tick box whether it's chosen
    // (-1: not a choice). Filled by the built-in controls; for a bare addHit, by accessible() or else its tooltip.
    std::wstring name;
    AccRole role = AccRole::Button;
    int selected = -1;
    std::wstring value;   // a slider's value in words ("40%")
    std::wstring help;    // its tooltip, when accessible() gave it a name of its own (suite 0.276)
};

// Interface zoom (suite 0.172; the content only since 0.173): each NorthRay window's content, between its bars, can be
// drawn larger or smaller, 50% to 200%, saved for that app on this PC. The bars, menus and message boxes stay as they are.
float interfaceZoomOf(HWND window);
// The DPI a window's menus and message boxes are drawn at (0.185): the display's, times the interface zoom when the
// window's "Also scale the bars, menus and messages" is on.
UINT uiDpiOf(HWND window);
const std::vector<float>& zoomSteps();   // 50%, 67%, 75%, 80%, 90%, 100%, 110%, 125%, 150%, 175%, 200%

struct WindowSpec {
    HINSTANCE instance = nullptr;
    const wchar_t* className = L"NorthRayWindow";
    const wchar_t* title = L"NorthRay";
    int iconId = 0;
    int width = 1180, height = 760;        // DIPs
    int minWidth = 860, minHeight = 560;   // DIPs
    int show = SW_SHOWNORMAL;
    // Window style. Apps that host child windows they don't draw themselves
    // (a browser engine's page) add WS_CLIPCHILDREN so painting skips them.
    DWORD style = WS_OVERLAPPEDWINDOW;
    // Post WM_QUIT when the window is destroyed. Apps whose message loop
    // belongs to someone else (CEF's) turn this off and quit it themselves.
    bool quitOnDestroy = true;
    // No Windows title bar: the app draws minimise, maximise and close itself
    // (drawCaptionButtons) in its own top area, and the empty part of that
    // area (the top `captionHeight` DIPs) moves the window.
    bool customFrame = false;
    float captionHeight = 40;
};

class AppWindow {
public:
    virtual ~AppWindow() = default;
    bool createWindow(const WindowSpec& spec);
    HWND hwnd() const { return hwnd_; }

protected:
    // Draw the whole window. W and H are in DIPs.
    virtual void drawFrame(float W, float H) = 0;
    // Return true if the key was handled.
    virtual bool onKeyDown(WPARAM vk, bool ctrl, bool shift) { (void)vk; (void)ctrl; (void)shift; return false; }
    virtual void onTimer(UINT_PTR id) { (void)id; }
    virtual void onSystemThemeChanged() {}
    virtual void onDestroy() {}
    // Messages the base doesn't handle (e.g. WM_APP notifications from worker threads).
    virtual LRESULT onMessage(UINT msg, WPARAM wp, LPARAM lp, bool& handled) {
        (void)msg; (void)wp; (void)lp; handled = false; return 0;
    }
    // Raw mouse hooks (DIP coordinates), for drag-and-drop, context menus and
    // extra scrolling areas. Return true to stop the base's own handling.
    virtual bool onMouseDown(float x, float y) { (void)x; (void)y; return false; }
    virtual void onMouseMove(float x, float y, bool leftDown) { (void)x; (void)y; (void)leftDown; }
    virtual bool onMouseUp(float x, float y) { (void)x; (void)y; return false; }
    virtual bool onRightClick(float x, float y) { (void)x; (void)y; return false; }
    virtual bool onWheel(float x, float y, float deltaLines) { (void)x; (void)y; (void)deltaLines; return false; }
    const std::string& hoverId() const { return hover_; }
    float mouseX() const { return mouseX_; }
    float mouseY() const { return mouseY_; }
    // The id under a point, from the last frame's hits ("" if none).
    std::string hitAt(float x, float y) const;
    void cancelPress() { pressed_.clear(); }
    // Clip for hits added outside beginScroll/endScroll (e.g. a second scrolling panel).
    void setHitClip(const Rect& r) { hitClip_ = r; hitClipSet_ = true; }
    void clearHitClip() { hitClipSet_ = false; }

    // Interface zoom (suite 0.172). Ctrl and + / - / 0, and Ctrl with the wheel, change it ("nearest wins": over
    // something with its own zoom, that zooms instead), as do Ctrl+Alt and + / - / 0 everywhere.
    // It applies to the zoom area (0.173): between beginZoomArea and endZoomArea in drawFrame, the app draws its content
    // laid out in the returned rect (the area at the zoom: {x, y, w / zoom, h / zoom}); its bars, drawn outside, keep their
    // size. Hits, sliders and scrolling registered inside are in that space, and the mouse is mapped into it when it's
    // over the area (the bars' space and the area's never overlap), so mouseX(), onMouseDown and the rest need no change.
    // Child windows placed inside take toWindow(rect) before converting to pixels (a rect outside the area's space, a
    // bar's, comes back as it was).
    Rect beginZoomArea(const Rect& area);
    void endZoomArea();
    Rect toWindow(const Rect& contentRect) const;
    // A point in window DIPs (from the system: a drop, the cursor) into the zoom area's space when it's over the area.
    void toArea(float& x, float& y) const { mapPoint(x, y); }
    float interfaceZoom() const { return zoom_; }
    void setInterfaceZoom(float zoom, bool announce = true);
    // Whole-window scaling (suite 0.185; off by default): the interface size also reaches the bars along the top and side,
    // menus and message boxes, as in 0.96. Then the whole window is drawn at the display's DPI times the zoom and the zoom
    // area adds nothing more (contentZoom() is 1). Kept for this app on this PC, beside the size.
    bool scalesWholeWindow() const { return whole_; }
    void setScaleWholeWindow(bool on);
    // The zoom the zoom area adds on top of gfx's DPI: the interface zoom, or 1 when the whole window scales. Anything
    // drawn at "display scale × zoom" by hand (pages, handles) uses gfx_.dpiScale() * contentZoom().
    // The words beside its tick box in zoomControl, in the app's own names for its bars ("the top bar, rail, menus...").
    void setWholeWindowLabel(std::wstring s) { wholeLabel_ = std::move(s); }
    float contentZoom() const { return whole_ ? 1.0f : zoom_; }
    void zoomStep(int direction);   // +1 larger, -1 smaller, 0 back to 100%
    // A place under the pointer with a Ctrl+wheel zoom of its own (a timeline, typeset pages): the wheel is the app's.
    virtual bool ownZoomAt(float x, float y) { (void)x; (void)y; return false; }
    // Ctrl and + / - / 0 belong to the app (the Browser zooms the web page with them); Ctrl+Alt still zooms the interface.
    virtual bool ctrlZoomKeysAreApps() const { return false; }
    // The zoom changed: native controls' fonts and child windows follow (the window is drawn again anyway).
    virtual void onInterfaceZoomChanged() {}
    // Settings' "Interface size": presets (Small, Default, Large, Extra large), a slider from 50% to 200% and a line
    // saying which keys change it. Returns the height it took.
    float zoomControl(const std::string& id, float x, float y, float w);

    // Hits whose id starts with this prefix come first in Tab order.
    virtual const char* navPrefix() const { return "nav:"; }

    void invalidate();
    void applyPalette(const Palette& p);

    // Scrollable content area: call beginScroll, draw content starting at the
    // returned y, then endScroll with the content's total height.
    float beginScroll(const Rect& clip);
    void endScroll(float contentHeight);
    // Back to the top, with the page fade-in (call when the page changes).
    void resetScroll();
    void scrollBy(float dy);
    // Where the scrolling area is scrolled to, for a window with several (NorthRay Files' panes and tabs).
    struct ScrollState { float scroll = 0, target = 0, content = 0, viewport = 0; };
    ScrollState scrollState() const { return {scroll_, scrollTarget_, contentHeight_, viewportHeight_}; }
    void setScrollState(const ScrollState& s) { scroll_ = s.scroll; scrollTarget_ = s.target; contentHeight_ = s.content; viewportHeight_ = s.viewport; }

    // Animation. Values ease towards their target over a few frames; the base
    // keeps repainting until everything has settled. With Windows' "Animation
    // effects" turned off, values jump straight to their targets.
    // A key seen for the first time starts at its target (nothing animates in
    // on first draw).
    float anim(const std::string& key, float target, float speed = 16.0f);
    float hoverAmount(const std::string& id) { return anim(id + "#hover", hovered(id) ? 1.0f : 0.0f, 18.0f); }
    // For positions in DIPs (selection highlights that slide).
    float slideTo(const std::string& key, float target) { return anim(key, target, 20.0f); }
    void setAnim(const std::string& key, float value);  // jump without animating
    bool animationsEnabled() const { return animationsOn_; }
    // Ambient motion (twinkling stars) on or off for this window; on by default. Apps that must
    // stay light (Capture) turn it off so an idle window doesn't redraw.
    void setAmbientAllowed(bool on) { ambientAllowed_ = on; }
    // Page fade-in progress, 0..1, eased (fast start, gentle landing).
    float pageProgress();
    // The page changed without its scroll going back to the top (a tab, another entry): fade it in again (suite 0.233).
    void pageChanged();
    // Every clickable area gives a soft press as it's clicked, fading after (suite 0.233); controls that draw their own
    // pressed look (they ask pressed(id)) are left alone. On by default.
    void setPressFeedback(bool on) { pressFx_ = on; }
    // A soft shadow under a raised card; `amount` 0..1 (e.g. hoverAmount).
    void softShadow(const Rect& r, float radius, float amount);
    // Status messages fade in and out: draw flashText() in flashColor(c).
    Color flashColor(Color c);

    // Controls
    bool hovered(const std::string& id) const { return hover_ == id; }
    bool focused(const std::string& id) const { return focus_ == id && keyboardFocus_; }
    bool hasKeyboardFocus() const { return keyboardFocus_ && !focus_.empty(); }
    // Asking marks the control as drawing its own pressed look, so the general press feedback leaves it alone.
    bool pressed(const std::string& id) const { ownPress_.insert(id); return pressed_ == id && hover_ == id; }
    void addHit(const std::string& id, const Rect& r, std::function<void()> action, bool focusable = true);
    // A tooltip for the hit area `id` (registered each frame, after or before its addHit): shown in a small
    // bubble by the pointer once it has rested there for half a second, and gone when it moves off or clicks.
    void tooltip(const std::string& id, std::wstring text);
    // What a screen reader says for the hit area `id` (UI Automation, suite 0.275): its name, what kind of control it is,
    // and for a choice or tick box whether it's chosen (-1: not one). Call each frame, before or after its addHit. The
    // built-in controls (button, linkText, segmented, chips, choiceList, slider) do this themselves from their words.
    void accessible(const std::string& id, std::wstring name, AccRole role = AccRole::Button, int selected = -1);
    // Says `text` to a screen reader now, without moving the focus (a flash message does this by itself).
    void announce(const std::wstring& text);
    void focusRing(const Rect& r);
    bool button(const std::string& id, const Rect& r, const std::wstring& label, std::function<void()> action,
                bool primary = false);
    void disabledButton(const Rect& r, const std::wstring& label);
    void calmFace(const std::string& id, const Rect& r, const std::wstring& label, Font f, bool enabled);
    // The width a calm button needs for `label` in the current label style (0.87): words with their icon, or the icon alone.
    float buttonWidth(const std::wstring& label, Font f = Font::Body);
    bool linkText(const std::string& id, float x, float y, const std::wstring& label, std::function<void()> action,
                  Font f = Font::Small);
    // A small button laid out by its own width (0.88): its icon and words, the icon alone (words as a tooltip) or the words
    // alone, by the label style. Returns how far the next one goes (its frame's width and a gap).
    float linkButton(const std::string& id, float x, float y, const std::wstring& label, std::function<void()> action,
                     Font f = Font::Small);
    void segmented(const std::string& id, const Rect& r, const std::vector<std::wstring>& options, int selected,
                   std::function<void(int)> onSelect);
    // Choices as a wrapping row of chips (0.170): every option visible, the chosen one filled in the ribbon colour. `dots`,
    // when given (one per option), draws a small bookmark in that colour before the words. Clicking the chosen chip
    // again calls onSelect(-1) when `canClear`. Returns the height used. Left/Right move between chips.
    float chips(const std::string& id, float x, float y, float w, const std::vector<std::wstring>& options, int selected,
                std::function<void(int)> onSelect, const std::vector<Color>* dots = nullptr, bool canClear = false);
    // Choices as a visible list, one per row, a round mark filled in the ribbon colour on the chosen one (0.172): for
    // choices whose words are too long for chips. One Tab stop, Left/Right/Up/Down... Returns the height used.
    float choiceList(const std::string& id, float x, float y, float w, const std::vector<std::wstring>& options, int selected,
                     std::function<void(int)> onSelect);
    // Declares a row of hit ids as one Tab stop with Left/Right between them (the focusable ones are the current one and the one with focus).
    void rover(std::vector<std::string> ids) { rovers_.push_back(std::move(ids)); }
    void tag(float x, float y, const std::wstring& label, Color c, float* outWidth = nullptr);
    float sectionLabel(float x, float y, float w, const std::wstring& label);
    // Horizontal slider, value 0..1. Mouse drag, or focus + Left/Right.
    void slider(const std::string& id, const Rect& r, float value, std::function<void(float)> onChange);

    // A short message, e.g. for a status bar. Clears itself after `seconds`.
    void flash(const std::wstring& message, int seconds = 4);
    // The same with an Undo button in it (the calm controls), for changes made at once instead of asked about first.
    void flashUndo(const std::wstring& message, std::function<void()> undo, int seconds = 8);
    // The calm, consistent controls (UI pass, 2026-11; Writing Studio first): every button, small button and link-button
    // drawn alike (one surface, one outline, one radius, the same type), with an icon from its words where there is one;
    // quieter notes in the corner, with Undo when given; livelier hover and page motion.
    void setCalmControls(bool on) { calm_ = on; }
    bool calmControls() const { return calm_; }
    const std::wstring& flashText() const { return flashVisible_ ? flash_ : empty_; }
    // The flash message as a toast: a small rounded note near the bottom of `area`
    // that rises in and fades out (the apps have no status bar).
    void drawToast(const Rect& area);

    void clearFocus() { focus_.clear(); keyboardFocus_ = false; }

    // Custom frame (WindowSpec::customFrame): minimise, maximise/restore and
    // close at the top right of `strip`. `onNight` for a dark background.
    // Maximise is reported to Windows as HTMAXBUTTON, so Windows 11 shows its
    // snap layouts over it. Returns the buttons' total width.
    float drawCaptionButtons(const Rect& strip, bool onNight);
    static constexpr float kCaptionButtonW = 46;
    void setCaptionHeight(float h) { captionHeight_ = h; }
    bool windowActive() const { return windowActive_; }
    bool maximized() const;

    Gfx gfx_;
    Palette pal_;

private:
    friend struct UiaAccess;
    // UI Automation (uia.cpp): the provider for the window's drawn controls, made when a screen reader first asks.
    void* uiaRoot_ = nullptr;
    std::shared_ptr<bool> uiaAlive_;
    std::string uiaFocusSent_;
    size_t uiaShape_ = 0;
    LRESULT uiaGetObject(WPARAM wp, LPARAM lp);
    void uiaAfterPaint();
    void uiaFocusChanged();
    void uiaDestroy();
    std::vector<std::tuple<std::string, std::wstring, AccRole, int>> accs_;
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handle(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void paint();
    void moveFocus(int dir);
    void activateFocused();
    void updateHover();

    HWND hwnd_ = nullptr;
    WindowSpec spec_;
    // Custom frame
    LRESULT frameMessage(UINT msg, WPARAM wp, LPARAM lp, bool& handled);
    float frameBorder() const;
    float captionHeight_ = 40;
    float zoom_ = 1.0f;
    UINT displayDpi() const;
    Rect zoomArea_{}, lastZoomArea_{};
    float areaZoom_ = 1.0f, lastAreaZoom_ = 1.0f;
    bool inZoom_ = false;
    bool whole_ = false;
    std::wstring wholeLabel_;   // whole-window scaling (0.185)
    void applyDpi();
    float rawMouseX_ = 0, rawMouseY_ = 0;   // window DIPs, for what's drawn over everything (the tooltip)
    void mapPoint(float& x, float& y) const;
    Rect maxButton_{};
    bool maxHover_ = false, maxPressed_ = false, trackingNc_ = false, windowActive_ = true;
    std::vector<Hit> hits_, lastHits_;
    std::vector<std::pair<std::string, std::wstring>> tips_;
    ULONGLONG hoverSince_ = 0;
    bool tipHidden_ = false;   // clicked: no tip until the pointer moves to something else
    void drawTooltip(float W, float H);
    std::string hover_, pressed_, focus_;
    mutable std::set<std::string> ownPress_;   // controls drawing their own press, this frame
    std::string pressFxId_;                     // the area last pressed, for the soft press (suite 0.233)
    bool pressFx_ = true;
    void drawPressFeedback(bool area);
    bool keyboardFocus_ = false;
    float mouseX_ = -1, mouseY_ = -1;
    bool trackingMouse_ = false;

    bool inScroll_ = false;
    Rect hitClip_;
    bool hitClipSet_ = false;
    Rect contentClip_;
    float scroll_ = 0, contentHeight_ = 0, viewportHeight_ = 0;

    struct SliderState { std::string id; Rect rect; float value; std::function<void(float)> onChange; };
    std::vector<SliderState> sliders_, lastSliders_;
    // Rows of choices that take one Tab stop and the arrow keys between them (0.170): each row's hit ids in order.
    std::vector<std::vector<std::string>> rovers_, lastRovers_;
    std::string dragging_;

    std::wstring flash_, empty_;
    std::function<void()> flashUndo_;
    bool calm_ = false;
    bool flashActive_ = false;
    bool flashVisible_ = false;      // still fading out after it expired
    double pageStart_ = -10;

    struct AnimState { float value = 0; unsigned frame = 0; };
    std::unordered_map<std::string, AnimState> anims_;
    unsigned frame_ = 0;
    float frameDt_ = 1.0f / 60;
    long long lastPaced_ = 0;   // when the last animation frame was asked for (QPC)
    long long lastFrameCounter_ = 0;
    bool animating_ = false;
    bool animationsOn_ = true;
    bool ambient_ = false;
    bool ambientAllowed_ = true;
    float scrollTarget_ = 0;
    double lastScrollTime_ = -10;
    void readAnimationSetting();
    double clockSeconds() const;
};

// Says `text` to a screen reader from any window of the app (UI Automation; nothing when none is listening). Menus and
// message boxes use it, being windows of their own (suite 0.276).
void speak(HWND hwnd, const std::wstring& text);

}  // namespace cjui

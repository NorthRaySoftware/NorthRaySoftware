// NorthRay Capture: web page sources (0.31). The portable part: a page source's settings, what
// counts as an address Capture will open, and NorthRay Browser's "Send to Capture" requests.
// Unit-tested; the page itself is drawn by WebView2 (src/video/web_source.cpp).
//
// A page is drawn at its own size (1920×1080 unless set), off screen, with a see-through
// background: an alert or chat overlay shows only what it draws. Its sound either plays on the
// speakers like any program's (so Desktop audio hears it), is muted, or gets its own channel in the
// mixer (process loopback, Windows 11).
#pragma once

#include <string>
#include <vector>

namespace ncap::web {

enum class Sound { Speakers, Muted, Mixer };
const char* soundKey(Sound s);   // "speakers", "muted", "mixer"
Sound soundFromKey(const std::string& k);   // Speakers for anything unknown
const char* soundLabel(Sound s);   // "Plays on your speakers", "Muted", "Its own channel in the mixer"

// The style every page gets unless its own replaces it: a see-through background, no margin, and
// no scroll bars (NorthRay shows none, and a scroll bar would be drawn into the stream).
extern const char* const kDefaultCss;

struct Page {
    std::string url;
    int width = 1920, height = 1080;
    int fps = 30;                       // how often the picture is taken (10..60)
    std::string css = kDefaultCss;      // added to the page after it loads
    Sound sound = Sound::Speakers;
    bool reloadWhenShown = false;       // load again each time its scene goes on air
    bool pauseWhenHidden = false;       // stop drawing (and its timers) while no shown scene has it
    double zoom = 1.0;                  // 0.25 .. 4
};

Page parse(const std::string& settingsJson);   // missing or bad values take the defaults
std::string toJson(const Page& p);
inline constexpr int kMinSide = 16, kMaxSide = 7680;

// What someone typed or pasted, as an address to open, or "" if Capture won't open it:
//   "example.com/alerts"        -> "https://example.com/alerts"
//   "http://localhost:8080/x"   -> kept (local overlay servers)
//   "C:\Overlays\clock.html"    -> "file:///C:/Overlays/clock.html"
//   "file:///C:/a.html"         -> kept
//   "javascript:...", "data:...", "ftp://...", "" or text with spaces -> ""
std::string normaliseUrl(const std::string& typed);
bool isLocalFile(const std::string& url);   // file:/// addresses
// A short name for the source: the site's host without "www.", or a file's name ("clock.html").
std::string nameFor(const std::string& url);
// A stable folder name for the page's own browser data (cookies, a chat's sign-in), so pages from
// different sites never share it: 16 hex digits from the host (or "files" for local pages).
std::string profileKey(const std::string& url);
// JavaScript that adds `css` to the page as a <style> element (the text safely quoted).
std::string cssScript(const std::string& css);
// "1920 × 1080 · 30 fps · sound on the speakers"
std::string describe(const Page& p);

// NorthRay Browser's Send to Capture (and anyone else's): `NorthRayCapture.exe --add-web <url>
// [--name <text>] [--size <w>x<h>]`. A running Capture gets the same request as JSON.
struct Request {
    std::string url;     // normalised; empty when the request isn't usable
    std::string name;    // a source name; nameFor(url) when none was given
    int width = 1920, height = 1080;
};
// From the arguments after the program's own name. False when there's no --add-web.
bool requestFromArgs(const std::vector<std::string>& args, Request& out);
std::string requestToJson(const Request& r);
bool requestFromJson(const std::string& json, Request& out);
// "1280x720", "1280×720", "1280 x 720" -> sizes within kMinSide..kMaxSide.
bool parseSize(const std::string& text, int& w, int& h);

}  // namespace ncap::web

// NorthRay Capture: web page sources (0.31).
//
// Each page runs in its own WebView2 on a thread of its own (WebView2 and Windows' compositor both
// want a single-threaded apartment with a message loop). The page is never put in a window on the
// screen: WebView2's composition controller draws it into a Windows.UI.Composition visual that Capture
// owns, and Windows.Graphics.Capture takes pictures of that visual (GraphicsCaptureItem.CreateFromVisual).
// That keeps the page's see-through parts, which a captured window would lose.
//
// Composition pictures have premultiplied alpha; Capture's sources are straight alpha, so each new
// picture is divided out on the graphics card as it's copied in.
//
// Sound: a page plays on the speakers like any program, unless it's muted, or given its own mixer
// channel: then Capture reads its browser processes' sound by process loopback (Windows 11).
//
// Pages from one site share a browser-data folder (cookies, a chat's sign-in) under Capture's
// state folder: %LOCALAPPDATA%\NorthRay\Capture\web\<profile key>.
#pragma once

#include "video/sources.hpp"

#include <memory>

namespace ncap::video {

std::shared_ptr<VideoSource> createWebSource(const std::string& settings);
// Is the WebView2 runtime installed? (Its version, or empty.)
std::wstring webRuntimeVersion();

}  // namespace ncap::video

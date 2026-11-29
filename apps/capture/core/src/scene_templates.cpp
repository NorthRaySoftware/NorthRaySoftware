#include "ncap/scene_templates.hpp"

namespace ncap::scene_templates {

const std::vector<const char*>& types() {
    static const std::vector<const char*> v = {"Gaming", "Just chatting", "Art", "Writing", "Music and radio", "Talk and watch-alongs", "Breaks"};
    return v;
}

// Places are fractions of the canvas (left, top, width). On a 16:9 canvas a camera is as tall as it is wide in these
// fractions; designs keep their page's shape: the chat box is about 2.25 times as tall as wide, the Writing card 3,
// now playing 0.35, the lower third 0.32, the show title 0.36, the socials bar 0.13 and the logo 1.8.
const std::vector<SceneTemplate>& all() {
    using K = PartKind;
    const Part frame{K::Design, "facecam-frame", 0, 0, 0, 1};
    static const std::vector<SceneTemplate> v = {
        // ---- Gaming
        {"gaming", "Gaming", "your screen, camera in the corner, chat and music",
         {{K::Display, "", 0, 0, 1}, {K::Camera, "", 0.745f, 0.715f, 0.235f}, frame, {K::Design, "chat-box", 0.012f, 0.30f, 0.20f},
          {K::Design, "now-playing", 0.012f, 0.02f, 0.27f}},
         "Gaming", true},
        {"gaming-top-left", "Gaming: camera above chat", "your screen, camera top left with chat under it, socials along the bottom",
         {{K::Display, "", 0, 0, 1}, {K::Camera, "", 0.015f, 0.03f, 0.2f}, frame, {K::Design, "chat-box", 0.012f, 0.27f, 0.2f},
          {K::Design, "socials-bar", 0.3f, 0.9f, 0.4f}},
         "Gaming", true},
        {"gaming-right", "Gaming: chat on the right", "your screen, camera and chat down the right, music bottom left",
         {{K::Display, "", 0, 0, 1}, {K::Camera, "", 0.79f, 0.04f, 0.19f}, frame, {K::Design, "chat-box", 0.78f, 0.27f, 0.21f},
          {K::Design, "now-playing", 0.012f, 0.9f, 0.25f}},
         "Gaming", true},
        {"gaming-no-camera-chat", "Gaming: no camera, with chat", "your screen with chat, music and your logo",
         {{K::Display, "", 0, 0, 1}, {K::Design, "chat-box", 0.012f, 0.25f, 0.2f}, {K::Design, "now-playing", 0.012f, 0.02f, 0.27f},
          {K::Design, "logo-watermark", 0.92f, 0.85f, 0.06f}},
         "Gaming", true},
        {"gaming-plain", "Gaming: camera in the corner", "your screen, camera bottom right, music",
         {{K::Display, "", 0, 0, 1}, {K::Camera, "", 0.745f, 0.715f, 0.235f}, frame, {K::Design, "now-playing", 0.012f, 0.02f, 0.27f}},
         "Gaming", false},
        {"gaming-top-left-plain", "Gaming: camera top left", "your screen, camera top left, socials along the bottom",
         {{K::Display, "", 0, 0, 1}, {K::Camera, "", 0.015f, 0.03f, 0.2f}, frame, {K::Design, "socials-bar", 0.3f, 0.9f, 0.4f}},
         "Gaming", false},
        {"gaming-screen-only", "Gaming: screen only", "your screen with your logo and what's playing",
         {{K::Display, "", 0, 0, 1}, {K::Design, "logo-watermark", 0.92f, 0.85f, 0.06f}, {K::Design, "now-playing", 0.012f, 0.9f, 0.25f}},
         "Gaming", false},
        {"gaming-lower-third", "Gaming: small camera and your name", "your screen, a small camera top right, your name bottom left",
         {{K::Display, "", 0, 0, 1}, {K::Camera, "", 0.80f, 0.03f, 0.18f}, frame, {K::Design, "lower-third", 0.02f, 0.82f, 0.4f}},
         "Gaming", false},
        // ---- Just chatting
        {"chatting", "Just chatting", "a big camera, chat beside it, your name, the aurora behind",
         {{K::AuroraSky, "", 0, 0, 1}, {K::Camera, "", 0.04f, 0.08f, 0.6f}, frame, {K::Design, "chat-box", 0.68f, 0.08f, 0.29f},
          {K::Design, "lower-third", 0.04f, 0.78f, 0.45f}},
         "Just chatting", true},
        {"chatting-centre", "Just chatting: camera in the middle", "the camera in the middle, chat on the right, your name under it",
         {{K::AuroraSky, "", 0, 0, 1}, {K::Camera, "", 0.12f, 0.12f, 0.56f}, frame, {K::Design, "chat-box", 0.72f, 0.1f, 0.25f},
          {K::Design, "lower-third", 0.12f, 0.78f, 0.42f}},
         "Just chatting", true},
        {"chatting-pulse", "Just chatting: with the music", "camera left, chat right, socials, an aurora that moves with the music",
         {{K::AuroraPulse, "", 0, 0, 1}, {K::Camera, "", 0.03f, 0.1f, 0.62f}, frame, {K::Design, "chat-box", 0.69f, 0.06f, 0.28f},
          {K::Design, "socials-bar", 0.2f, 0.9f, 0.6f}},
         "Just chatting", true},
        {"chatting-big", "Just chatting: big camera", "a big camera with your name, the aurora behind",
         {{K::AuroraSky, "", 0, 0, 1}, {K::Camera, "", 0.1f, 0.07f, 0.8f}, frame, {K::Design, "lower-third", 0.1f, 0.8f, 0.45f}},
         "Just chatting", false},
        {"chatting-music", "Just chatting: camera and music", "camera left, what's playing and your socials on the right",
         {{K::AuroraPulse, "", 0, 0, 1}, {K::Camera, "", 0.05f, 0.1f, 0.6f}, frame, {K::Design, "now-playing", 0.68f, 0.12f, 0.29f},
          {K::Design, "socials-bar", 0.68f, 0.3f, 0.29f}},
         "Just chatting", false},
        {"chatting-full", "Just chatting: full camera", "the camera filling the screen, your name and logo",
         {{K::AuroraSky, "", 0, 0, 1}, {K::Camera, "", 0.1f, 0.06f, 0.8f}, frame, {K::Design, "lower-third", 0.08f, 0.8f, 0.42f},
          {K::Design, "logo-watermark", 0.9f, 0.06f, 0.06f}},
         "Just chatting", false},
        // ---- Art
        {"art-chat", "Art: chat on the left", "your drawing app, camera top right, chat left, socials",
         {{K::Display, "", 0, 0, 1}, {K::Camera, "", 0.775f, 0.03f, 0.205f}, frame, {K::Design, "chat-box", 0.012f, 0.2f, 0.2f},
          {K::Design, "socials-bar", 0.25f, 0.91f, 0.5f}},
         "Art", true},
        {"art-right", "Art: camera and chat on the right", "your drawing app, camera, chat and music down the right",
         {{K::Display, "", 0, 0, 1}, {K::Camera, "", 0.8f, 0.03f, 0.18f}, frame, {K::Design, "chat-box", 0.79f, 0.24f, 0.2f},
          {K::Design, "now-playing", 0.79f, 0.75f, 0.2f}},
         "Art", true},
        {"art-no-camera-chat", "Art: no camera, with chat", "your drawing app with chat, socials and your logo",
         {{K::Display, "", 0, 0, 1}, {K::Design, "chat-box", 0.012f, 0.2f, 0.2f}, {K::Design, "socials-bar", 0.25f, 0.91f, 0.5f},
          {K::Design, "logo-watermark", 0.92f, 0.03f, 0.06f}},
         "Art", true},
        {"art", "Art", "your drawing app full screen, camera in the corner, socials",
         {{K::Display, "", 0, 0, 1}, {K::Camera, "", 0.775f, 0.03f, 0.205f}, frame, {K::Design, "now-playing", 0.012f, 0.02f, 0.25f},
          {K::Design, "socials-bar", 0.2f, 0.905f, 0.6f}},
         "Art", false},
        {"art-bottom-left", "Art: camera bottom left", "your drawing app, camera bottom left, your logo",
         {{K::Display, "", 0, 0, 1}, {K::Camera, "", 0.02f, 0.74f, 0.22f}, frame, {K::Design, "logo-watermark", 0.92f, 0.03f, 0.06f}},
         "Art", false},
        {"art-canvas-only", "Art: the canvas only", "your drawing app, your name and what's playing",
         {{K::Display, "", 0, 0, 1}, {K::Design, "lower-third", 0.02f, 0.84f, 0.38f}, {K::Design, "now-playing", 0.73f, 0.02f, 0.25f}},
         "Art", false},
        // ---- Writing
        {"reading", "Reading and writing", "your book's card, how the writing's going, camera, chat, the aurora behind",
         {{K::AuroraSky, "", 0, 0, 1}, {K::Camera, "", 0.04f, 0.08f, 0.46f}, frame, {K::Design, "chat-box", 0.04f, 0.58f, 0.18f},
          {K::Design, "writing", 0.66f, 0.04f, 0.3f}},
         "Writing", true},
        {"writing-screen-chat", "Writing: your screen, card and chat", "your writing on screen, the Writing card and camera on the right, chat left",
         {{K::Display, "", 0, 0, 1}, {K::Design, "writing", 0.76f, 0.02f, 0.22f}, {K::Design, "chat-box", 0.012f, 0.3f, 0.18f},
          {K::Camera, "", 0.8f, 0.72f, 0.18f}, {K::Design, "facecam-frame", 0, 0, 0, 3}},
         "Writing", true},
        {"writing-camera-chat", "Writing: camera, card and chat", "the camera in the middle, the Writing card right, chat left, the aurora behind",
         {{K::AuroraSky, "", 0, 0, 1}, {K::Camera, "", 0.29f, 0.06f, 0.42f}, frame, {K::Design, "writing", 0.74f, 0.02f, 0.24f},
          {K::Design, "chat-box", 0.012f, 0.04f, 0.22f}, {K::Design, "lower-third", 0.29f, 0.56f, 0.42f}},
         "Writing", true},
        {"writing-screen", "Writing: your screen and the card", "your writing on screen, the Writing card and camera on the right",
         {{K::Display, "", 0, 0, 1}, {K::Design, "writing", 0.76f, 0.02f, 0.22f}, {K::Camera, "", 0.8f, 0.72f, 0.18f}, {K::Design, "facecam-frame", 0, 0, 0, 2}},
         "Writing", false},
        {"writing-camera", "Writing: camera and the card", "the camera and your name on the left, the Writing card on the right",
         {{K::AuroraSky, "", 0, 0, 1}, {K::Camera, "", 0.04f, 0.1f, 0.55f}, frame, {K::Design, "writing", 0.66f, 0.03f, 0.3f},
          {K::Design, "lower-third", 0.04f, 0.75f, 0.45f}},
         "Writing", false},
        {"writing-card-only", "Writing: the card on its own", "the Writing card in the middle, socials, an aurora that moves with the music",
         {{K::AuroraPulse, "", 0, 0, 1}, {K::Design, "writing", 0.36f, 0.03f, 0.28f}, {K::Design, "socials-bar", 0.2f, 0.9f, 0.6f}},
         "Writing", false},
        // ---- Music and radio
        {"radio-chat", "Radio show: with chat", "the show's title, now playing, camera, chat, an aurora that moves with the music",
         {{K::AuroraPulse, "", 0, 0, 1}, {K::Camera, "", 0.4f, 0.08f, 0.34f}, frame, {K::Design, "show-title", 0.04f, 0.1f, 0.33f},
          {K::Design, "now-playing", 0.04f, 0.3f, 0.33f}, {K::Design, "chat-box", 0.77f, 0.06f, 0.21f}, {K::Design, "socials-bar", 0.2f, 0.9f, 0.6f}},
         "Music and radio", true},
        {"music-chat", "Music: listening along", "what's playing and the show's title, chat on the right, no camera",
         {{K::AuroraPulse, "", 0, 0, 1}, {K::Design, "now-playing", 0.04f, 0.08f, 0.45f}, {K::Design, "show-title", 0.04f, 0.3f, 0.45f},
          {K::Design, "chat-box", 0.7f, 0.06f, 0.27f}, {K::Design, "socials-bar", 0.2f, 0.9f, 0.6f}},
         "Music and radio", true},
        {"radio", "Radio show", "the show's title, now playing, camera, an aurora that moves with the music",
         {{K::AuroraPulse, "", 0, 0, 1}, {K::Camera, "", 0.58f, 0.1f, 0.38f}, frame, {K::Design, "show-title", 0.04f, 0.12f, 0.5f},
          {K::Design, "now-playing", 0.04f, 0.4f, 0.4f}, {K::Design, "socials-bar", 0.2f, 0.905f, 0.6f}},
         "Music and radio", false},
        {"music", "Music: now playing", "the show's title and what's playing in the middle, no camera",
         {{K::AuroraPulse, "", 0, 0, 1}, {K::Design, "show-title", 0.25f, 0.25f, 0.5f}, {K::Design, "now-playing", 0.25f, 0.5f, 0.5f},
          {K::Design, "socials-bar", 0.2f, 0.9f, 0.6f}},
         "Music and radio", false},
        // ---- Talk and watch-alongs
        {"talk-chat", "Talk show: with chat", "camera, the show's title, chat on the right, your name",
         {{K::AuroraSky, "", 0, 0, 1}, {K::Camera, "", 0.04f, 0.18f, 0.6f}, frame, {K::Design, "show-title", 0.04f, 0.02f, 0.4f},
          {K::Design, "chat-box", 0.68f, 0.18f, 0.29f}, {K::Design, "lower-third", 0.04f, 0.82f, 0.42f}},
         "Talk and watch-alongs", true},
        {"watch-along-chat", "Watch-along: with chat", "what you're watching on screen, camera and chat on the right",
         {{K::Display, "", 0, 0, 1}, {K::Camera, "", 0.8f, 0.04f, 0.18f}, frame, {K::Design, "chat-box", 0.79f, 0.26f, 0.2f},
          {K::Design, "show-title", 0.012f, 0.02f, 0.3f}},
         "Talk and watch-alongs", true},
        {"talk", "Talk show", "a big camera, the show's title, your name",
         {{K::AuroraSky, "", 0, 0, 1}, {K::Camera, "", 0.15f, 0.16f, 0.7f}, frame, {K::Design, "show-title", 0.04f, 0.02f, 0.4f},
          {K::Design, "lower-third", 0.15f, 0.8f, 0.42f}},
         "Talk and watch-alongs", false},
        {"watch-along", "Watch-along", "what you're watching on screen, camera in the corner, the show's title",
         {{K::Display, "", 0, 0, 1}, {K::Camera, "", 0.8f, 0.04f, 0.18f}, frame, {K::Design, "show-title", 0.012f, 0.02f, 0.3f}},
         "Talk and watch-alongs", false},
        // ---- Breaks
        {"starting-soon-chat", "Starting soon, with chat", "the Starting Soon screen with chat on the right",
         {{K::Design, "starting-soon", 0, 0, 1}, {K::Design, "chat-box", 0.76f, 0.2f, 0.22f}}, "Breaks", true},
        {"brb-chat", "Be right back, with chat", "the Be Right Back screen with chat on the right",
         {{K::Design, "be-right-back", 0, 0, 1}, {K::Design, "chat-box", 0.76f, 0.2f, 0.22f}}, "Breaks", true},
        {"ending-chat", "Ending, with chat", "the Ending screen with chat on the right",
         {{K::Design, "ending", 0, 0, 1}, {K::Design, "chat-box", 0.76f, 0.2f, 0.22f}}, "Breaks", true},
        {"starting-soon", "Starting soon", "the Starting Soon screen", {{K::Design, "starting-soon", 0, 0, 1}}, "Breaks", false},
        {"brb", "Be right back", "the Be Right Back screen", {{K::Design, "be-right-back", 0, 0, 1}}, "Breaks", false},
        {"ending", "Ending", "the Ending screen", {{K::Design, "ending", 0, 0, 1}}, "Breaks", false},
    };
    return v;
}

Rect place(const Part& p, float cw, float ch, float dw, float dh) {
    const float x = p.x * cw, y = p.y * ch, w = p.w * cw;
    switch (p.kind) {
        case PartKind::Display:
        case PartKind::AuroraSky:
        case PartKind::AuroraPulse: return {x, y, w, w * ch / cw};
        case PartKind::Camera: return {x, y, w, w * 9 / 16};
        case PartKind::Design: return {x, y, w, dw > 0 ? w * dh / dw : w * 9 / 16};
    }
    return {x, y, w, w};
}

Rect frameAround(const Rect& camera, float dw, float dh, const Rect& hole) {
    if (hole.w <= 0 || hole.h <= 0) return camera;
    const float sx = camera.w / hole.w, sy = camera.h / hole.h;
    return {camera.x - hole.x * sx, camera.y - hole.y * sy, dw * sx, dh * sy};
}

}  // namespace ncap::scene_templates

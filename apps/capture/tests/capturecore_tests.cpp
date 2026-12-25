#include <tuple>
#include <set>
// Unit tests for NorthRay Capture's portable core. Dependency-free like the other suites.
#include "ncap/audio.hpp"
#include "ncap/segment.hpp"
#include "ncap/control.hpp"
#include "ncap/diag.hpp"
#include "ncap/media.hpp"
#include "ncap/mkv.hpp"
#include "ncap/oauth.hpp"
#include "ncap/transition.hpp"
#include "ncap/sourceutil.hpp"
#include "ncap/dsp.hpp"
#include "ncap/border.hpp"
#include "ncap/chat.hpp"
#include "ncap/mp4.hpp"
#include "ncap/profiles.hpp"
#include "ncap/wizard.hpp"
#include "ncap/soundboard.hpp"
#include "ncap/keying.hpp"
#include "ncap/design.hpp"
#include "ncap/plugins.hpp"
#include "ncap/rtmp.hpp"
#include "ncap/placement.hpp"
#include "ncap/aurora_sky.hpp"
#include "ncap/automation.hpp"
#include "ncap/checklist.hpp"
#include "ncap/gif.hpp"
#include "ncap/hotkeys.hpp"
#include "ncap/live.hpp"
#include "ncap/pointer.hpp"
#include "ncap/scene_templates.hpp"
#include "ncap/music_collection.hpp"
#include "ncap/visualiser.hpp"
#include "ncap/routing.hpp"
#include "ncap/backup.hpp"
#include "ncap/obs_import.hpp"
#include "ncap/grade.hpp"
#include "ncap/ink.hpp"
#include "ncap/replay.hpp"
#include "ncap/web.hpp"
#include "ncap/webm.hpp"

#include <cmath>
#include "ncap/scenes.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <cstring>
#include <string>

using namespace ncap;
namespace media = ncap::media;

static int g_failed = 0, g_passed = 0;
#define CHECK(cond)                                                                        \
    do {                                                                                   \
        if (cond) ++g_passed;                                                              \
        else { ++g_failed; std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

static void testItemEditing() {
    std::printf("item editing\n");
    SceneCollection c;
    const Id sc = c.current();
    const Id a = c.addSource(SourceKind::Display, "Display");
    const Id b = c.addSource(SourceKind::Camera, "Webcam");
    const Id ia = c.addItem(sc, a), ib = c.addItem(sc, b);
    CHECK(!c.renameSource(b, " display ") && !c.renameSource(b, "  ") && c.renameSource(b, " Face cam "));
    CHECK(c.source(b)->name == "Face cam");
    Transform t;
    t.x = 10;
    t.flipH = true;
    const auto before = c.changes();
    CHECK(c.setTransform(sc, ia, t) && c.changes() == before + 1);
    CHECK(c.setTransform(sc, ia, t) && c.changes() == before + 1);   // unchanged: no new change
    CHECK(c.setItemVisible(sc, ib, false) && !c.item(sc, ib)->visible);
    CHECK(c.setItemLocked(sc, ia, true) && c.item(sc, ia)->locked);
    CHECK(c.moveItem(sc, ia, 1) && c.scene(sc)->items.back().id == ia);   // to the top
    CHECK(!c.moveItem(sc, ia, 5));                                         // already there
    CHECK(c.moveItem(sc, ia, -100) && c.scene(sc)->items.front().id == ia);
    CHECK(c.setSourceSettings(a, "{\"monitor\":1}") && !c.setSourceSettings("nope", "{}"));
    c.addSource(SourceKind::InputAudio, "Microphone");   // sound: in no scene, yet in use
    CHECK(c.unusedSources().empty());
    SceneCollection d;
    CHECK(d.fromJson(c.toJson()));
    const SceneItem* back = d.item(sc, ia);
    CHECK(back && back->transform.x == 10 && back->transform.flipH && !back->transform.flipV && back->locked);
    CHECK(d.source(b)->name == "Face cam" && !d.item(sc, ib)->visible);
}

static bool near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) <= eps; }

static void testPlacement() {
    std::printf("placement\n");
    Transform t;
    // The source's own size, less the crop, when the transform has none.
    t.cropLeft = 100;
    t.cropRight = 20;
    Box f = frameOf(t, 1920, 1080);
    CHECK(near(f.w, 1800) && near(f.h, 1080));
    CHECK(frameOf(Transform{}, 0, 0).w == 0);   // nothing captured yet: no size
    t = {};
    t.x = 100;
    t.y = 50;
    t.width = 400;
    t.height = 200;
    CHECK(hits(t, 0, 0, {110, 60}) && !hits(t, 0, 0, {90, 60}) && !hits(t, 0, 0, {510, 60}));
    // Rotated a quarter turn about its centre (300, 150): it now stands 200 wide, 400 tall.
    Transform r = rotateBy(t, 0, 0, 90);
    Box b = boundsOf(r, 0, 0);
    CHECK(near(b.x, 200) && near(b.y, -50) && near(b.w, 200) && near(b.h, 400));
    CHECK(hits(r, 0, 0, {300, 0}) && !hits(r, 0, 0, {120, 150}));
    CHECK(near(rotateBy(r, 0, 0, -180).rotation, 270) && near(rotateBy(r, 0, 0, 270).rotation, 0));

    // Topmost visible item under the point.
    SceneItem a, c;
    a.id = "a";
    a.transform = t;
    c.id = "c";
    c.transform = t;
    c.transform.x = 300;
    std::vector<SceneItem> items{a, c};
    std::vector<ItemSize> sizes{{0, 0}, {0, 0}};
    CHECK(itemAt(items, sizes, {350, 100}) == "c" && itemAt(items, sizes, {150, 100}) == "a" && itemAt(items, sizes, {5, 5}).empty());
    items[1].visible = false;
    CHECK(itemAt(items, sizes, {350, 100}) == "a");

    // Handles.
    CHECK(handleAt(t, 0, 0, {102, 52}, 8) == Handle::TopLeft);
    CHECK(handleAt(t, 0, 0, {300, 250}, 8) == Handle::Bottom);
    CHECK(handleAt(t, 0, 0, {300, 150}, 8) == Handle::None);
    CHECK(handleCursor(Handle::Right, 0) == 0 && handleCursor(Handle::Right, 90) == 1 && handleCursor(Handle::TopLeft, 0) == 2 &&
          handleCursor(Handle::TopRight, 0) == 3 && handleCursor(Handle::TopLeft, 90) == 3);

    // Dragging the bottom-right corner keeps the shape; the top-left stays put.
    Transform g = resizeBy(t, 0, 0, Handle::BottomRight, {200, 10}, false);
    CHECK(near(g.x, 100) && near(g.y, 50) && near(g.width, 600) && near(g.height, 300));
    // Free (Shift): each way on its own.
    g = resizeBy(t, 0, 0, Handle::BottomRight, {200, 10}, true);
    CHECK(near(g.width, 600) && near(g.height, 210));
    // The left edge: the right edge stays at 500.
    g = resizeBy(t, 0, 0, Handle::Left, {-50, 99}, false);
    CHECK(near(g.x, 50) && near(g.width, 450) && near(g.height, 200) && near(g.y, 50));
    // Never inside out.
    g = resizeBy(t, 0, 0, Handle::Right, {-1000, 0}, false);
    CHECK(near(g.width, 2) && near(g.x, 100));
    // Rotated: dragging the (rotated) right edge outwards along its own direction, the left edge stays.
    Transform rot = rotateBy(t, 0, 0, 90);
    const Vec2 leftBefore = handlePoint(rot, 0, 0, Handle::Left);
    g = resizeBy(rot, 0, 0, Handle::Right, {0, 100}, false);   // the frame's right edge points down after +90°
    const Vec2 leftAfter = handlePoint(g, 0, 0, Handle::Left);
    CHECK(near(g.width, 500) && near(leftBefore.x, leftAfter.x) && near(leftBefore.y, leftAfter.y));

    // Alt+drag crops: a 1920x1080 source shown at half size (960x540 at 0,0).
    Transform half;
    half.width = 960;
    half.height = 540;
    Transform k = cropBy(half, 1920, 1080, Handle::Left, {100, 0});   // 100 frame px = 200 source px
    CHECK(near(k.cropLeft, 200) && near(k.x, 100) && near(k.width, 860) && near(k.cropRight, 0));
    k = cropBy(k, 1920, 1080, Handle::Left, {-500, 0});   // uncropping stops at the source's edge
    CHECK(near(k.cropLeft, 0) && near(k.x, 0) && near(k.width, 960));
    Transform mirrored = half;
    mirrored.flipH = true;
    k = cropBy(mirrored, 1920, 1080, Handle::Left, {100, 0});   // mirrored: the frame's left is the source's right
    CHECK(near(k.cropRight, 200) && near(k.cropLeft, 0));
    k = cropBy(half, 1920, 1080, Handle::BottomRight, {-2000, -2000});   // never below 1 source pixel
    CHECK(k.width > 0 && near(k.cropRight, 1919, 0.5f) && near(k.cropBottom, 1079, 0.5f));

    // Snapping to the canvas's edges and centre lines.
    Vec2 s = snapOffset({3, 500, 100, 80}, 1920, 1080, 8);
    CHECK(near(s.x, -3) && near(s.y, 0));
    s = snapOffset({905, 497, 100, 80}, 1920, 1080, 8);   // centre at 955 → 960; centre 537 → 540
    CHECK(near(s.x, 5) && near(s.y, 3));
    CHECK(near(snapOffset({300, 300, 100, 100}, 1920, 1080, 8).x, 0));

    // Quick placements.
    Transform q;
    q = fitToCanvas(q, 1280, 1024, 1920, 1080);   // a 5:4 picture on a 16:9 canvas: full height, centred
    CHECK(near(q.height, 1080) && near(q.width, 1350) && near(q.x, 285) && near(q.y, 0));
    Transform side = rotateBy(Transform{}, 1920, 1080, 90);
    side = fitToCanvas(side, 1920, 1080, 1920, 1080);   // on its side: 1080 tall when stood up
    b = boundsOf(side, 1920, 1080);
    CHECK(near(b.h, 1080, 0.1f) && near(b.y, 0, 0.1f) && near(b.x + b.w / 2, 960, 0.1f));
    q = stretchToCanvas(Transform{}, 640, 480, 1920, 1080);
    CHECK(near(q.width, 1920) && near(q.height, 1080) && near(q.x, 0));
    q = centreOnCanvas(Transform{}, 640, 480, 1920, 1080);
    CHECK(near(q.x, 640) && near(q.y, 300) && q.width == 0);
    Transform messy = t;
    messy.rotation = 33;
    messy.flipH = true;
    messy.opacity = 0.5f;
    q = resetTransform(messy);
    CHECK(q.x == 0 && q.width == 0 && q.rotation == 0 && !q.flipH && near(q.opacity, 0.5f));

    // Finding a window again.
    std::vector<WindowIdentity> wins{{"Notepad", "Notepad", "notepad.exe"},
                                     {"Minecraft 1.21.4 - Singleplayer", "GLFW30", "javaw.exe"},
                                     {"Minecraft 1.21.4", "GLFW30", "javaw.exe"},
                                     {"Minecraft* launcher", "Chrome_WidgetWin_1", "MinecraftLauncher.exe"}};
    CHECK(matchWindow({"Minecraft 1.21.4", "GLFW30", "javaw.exe"}, wins) == 2);
    CHECK(matchWindow({"Minecraft 1.21.4 - Multiplayer (3rd-party Server)", "GLFW30", "JAVAW.EXE"}, wins) == 1);
    CHECK(matchWindow({"Discord", "Chrome_WidgetWin_1", "Discord.exe"}, wins) == -1);
    CHECK(matchWindow({"Notepad", "", ""}, wins) == 0 && matchWindow({"Something", "", ""}, wins) == -1);
}

static void testAudio() {
    std::printf("audio\n");
    using namespace ncap::audio;
    CHECK(near(dbToGain(0), 1) && near(dbToGain(-6.0206f), 0.5f, 0.001f) && dbToGain(-100) == 0 && dbToGain(-120) == 0);
    CHECK(near(gainToDb(1), 0) && near(gainToDb(0.5f), -6.02f) && gainToDb(0) == kSilenceDb);
    CHECK(faderToGain(1) == 1 && faderToGain(0) == 0 && near(gainToDb(faderToGain(0.5f)), -18.06f, 0.05f));
    CHECK(near(gainToFader(faderToGain(0.37f)), 0.37f, 0.0001f) && gainToFader(0) == 0 && gainToFader(4) == 1);
    CHECK(dbText(-0.01f) == L"0.0 dB" && dbText(-6.04f) == L"-6.0 dB" && dbText(-100) == L"-∞ dB");

    float block[8] = {0.1f, -0.7f, -0.3f, 0.2f, 0.25f, 0.0f, 0.0f, 0.05f};
    CHECK(near(peakOf(block, 4, 0), 0.3f) && near(peakOf(block, 4, 1), 0.7f));
    float dst[8] = {};
    mixInto(dst, block, 8, 0.5f);
    mixInto(dst, block, 8, 0.5f);
    CHECK(near(dst[1], -0.7f) && near(dst[2], -0.3f));

    // The meter: up at once, down at 20 dB/s, the hold line for 1.5 s.
    Meter m;
    m.feed(1.0f, 0);
    CHECK(near(m.level(0), 0) && m.clipped(1.0) && !m.clipped(2.0));
    m.feed(0.1f, 0.5);   // -20 dB arrives while the level has only fallen to -10
    CHECK(near(m.level(0.5), -10) && near(m.hold(0.5), 0));
    CHECK(near(m.level(1.0), -20) && near(m.hold(1.4), 0) && near(m.hold(1.6), m.level(1.6)));
    CHECK(m.level(10) == kSilenceDb);

    // The ring: in order, wrapping round, never more than there's room for.
    Ring r(4);
    const float a[6] = {1, 1, 2, 2, 3, 3};
    CHECK(r.write(a, 3) == 3 && r.available() == 3);
    float out[8] = {};
    CHECK(r.read(out, 2) == 2 && out[0] == 1 && out[2] == 2 && r.available() == 1);
    const float b[6] = {4, 4, 5, 5, 6, 6};
    CHECK(r.write(b, 3) == 3 && r.available() == 4);   // wraps
    CHECK(r.write(b, 1) == 0);                          // full
    CHECK(r.read(out, 8) == 4 && out[0] == 3 && out[2] == 4 && out[6] == 6);
    CHECK(r.writeSilence(2) == 2);
    r.skip(1);
    CHECK(r.available() == 1 && r.read(out, 1) == 1 && out[0] == 0);

    const auto h = wavHeader(48000, 2, 3840);
    CHECK(h.size() == 44 && h[0] == 'R' && h[8] == 'W' && h[20] == 3 && h[22] == 2 && h[34] == 32 && h[40] == 0x00 && h[41] == 0x0F);
}

static void testMedia() {
    std::printf("media\n");
    using namespace ncap::media;
    // An access unit: AUD, SPS, PPS, IDR slice; mixed 3- and 4-byte start codes.
    const Bytes au = {0, 0, 0, 1, 0x09, 0xF0, 0, 0, 0, 1, 0x67, 0x64, 0x00, 0x28, 0xAC, 0, 0, 1, 0x68, 0xEE, 0x3C, 0x80, 0, 0, 1, 0x65, 0x88, 0x84, 0x00};
    const auto nals = nalUnits(au.data(), au.size());
    CHECK(nals.size() == 4 && nalType(nals[1].first) == 7 && nals[1].second == 5 && nalType(nals[3].first) == 5 && nals[3].second == 4);
    CHECK(containsKeyframe(au.data(), au.size()));
    Bytes sps, pps;
    CHECK(findParameterSets(au.data(), au.size(), sps, pps) && sps.size() == 5 && pps.size() == 4);
    const Bytes lp = annexBToLengthPrefixed(au.data(), au.size(), true);   // only the slice is left
    CHECK(lp.size() == 8 && lp[3] == 4 && lp[4] == 0x65);
    CHECK(annexBToLengthPrefixed(au.data(), au.size(), false).size() == 4 * 4 + 2 + 5 + 4 + 4);
    const Bytes c = avcC(sps, pps);
    CHECK(c.size() == 6 + 2 + 5 + 1 + 2 + 4 && c[0] == 1 && c[1] == 0x64 && c[3] == 0x28 && c[4] == 0xFF && c[5] == 0xE1 && c[7] == 5);
    const Bytes asc = aacConfig(48000, 2);
    CHECK(asc.size() == 2 && asc[0] == 0x11 && asc[1] == 0x90 && aacConfig(44100, 2)[1] == 0x10 && aacConfig(12345, 2).empty());
    CHECK(recordingName(2026, 11, 4, 9, 5, 3) == "2026-11-04 09-05-03");

    // Interleaving: video every 16.7 ms, audio every 21.3 ms; out in time order, and nothing waits
    // on a stream that has gone quiet for longer than the limit.
    Interleaver il(2, 100000);
    auto pkt = [](int s, std::int64_t t) {
        Packet p;
        p.stream = s;
        p.pts = p.dts = t;
        return p;
    };
    il.push(pkt(0, 0));
    il.push(pkt(0, 16667));
    Packet out;
    CHECK(!il.pop(out));   // audio may still bring something earlier
    il.push(pkt(1, 0));
    il.push(pkt(1, 21333));
    std::vector<std::int64_t> order;
    while (il.pop(out)) order.push_back(out.dts * 10 + out.stream);
    CHECK(order.size() == 3 && order[0] == 0 && order[1] == 1 && order[2] == 166670);   // audio 21333 waits for video's next
    for (int i = 2; i < 12; ++i) il.push(pkt(0, i * 16667));   // audio stops: video carries on after 100 ms
    int released = 0;
    while (il.pop(out)) ++released;
    CHECK(released == 11 && il.queued() == 0);   // the quiet audio holds nothing up
    Interleaver fresh(2, 100000);                  // a stream that hasn't started yet is waited for, up to the limit
    fresh.push(pkt(0, 0));
    CHECK(!fresh.pop(out));
    fresh.push(pkt(0, 150000));
    CHECK(fresh.pop(out) && out.dts == 0);
    CHECK(fresh.drain(out) && out.dts == 150000 && !fresh.drain(out));

    // The Matroska writer: header, blocks, and the sizes and duration filled in at the end.
    ncap::mkv::MemorySink sink;
    ncap::mkv::Writer w;
    ncap::mkv::VideoTrack v;
    v.width = 1280;
    v.height = 720;
    v.fps = 30;
    v.avcC = c;
    CHECK(w.begin(&sink, v, {{"Track 1", 48000, 2, asc}, {"Microphone", 48000, 2, asc}}, "NorthRay Capture test"));
    CHECK(sink.bytes.size() > 40 && sink.bytes[0] == 0x1A && sink.bytes[1] == 0x45 && sink.bytes[2] == 0xDF && sink.bytes[3] == 0xA3);
    CHECK(w.video(0, true, lp) && w.audio(0, 0, {1, 2, 3}) && w.audio(1, 10000, {4, 5}) && w.video(33333, false, lp) && w.video(1000000, true, lp));
    const std::size_t before = sink.bytes.size();
    CHECK(w.finish() && sink.bytes.size() > before && w.durationUs() == 1000000);
    // The segment's size is no longer "unknown".
    std::size_t seg = 0;
    for (std::size_t i = 0; i + 4 < sink.bytes.size(); ++i)
        if (sink.bytes[i] == 0x18 && sink.bytes[i + 1] == 0x53 && sink.bytes[i + 2] == 0x80 && sink.bytes[i + 3] == 0x67) {
            seg = i + 4;
            break;
        }
    CHECK(seg > 0 && sink.bytes[seg] == 0x01 && sink.bytes[seg + 7] != 0xFF);
}

static void testRtmp() {
    std::printf("rtmp\n");
    using namespace ncap::rtmp;
    Url u;
    std::string key;
    CHECK(parseUrl("rtmps://ingest.global-contribute.live-video.net/app", u, &key) && u.tls && u.port == 443 && u.app == "app" &&
          u.host == "ingest.global-contribute.live-video.net" && u.tcUrl == "rtmps://ingest.global-contribute.live-video.net/app" && key.empty());
    CHECK(parseUrl(" rtmp://a.rtmp.youtube.com/live2/ ", u) && !u.tls && u.port == 1935 && u.app == "live2" && u.tcUrl == "rtmp://a.rtmp.youtube.com/live2");
    CHECK(parseUrl("rtmps://a.rtmps.youtube.com:443/live2", u) && u.port == 443 && u.tcUrl == "rtmps://a.rtmps.youtube.com/live2");
    CHECK(parseUrl("RTMP://127.0.0.1:19350/live/abc-123", u, &key) && u.port == 19350 && u.app == "live" && key == "abc-123" &&
          u.tcUrl == "rtmp://127.0.0.1:19350/live");
    CHECK(!parseUrl("https://twitch.tv", u) && !parseUrl("rtmp://", u) && !parseUrl("rtmp://host", u) && !parseUrl("rtmp://host:99999/app", u) &&
          !parseUrl("rtmp://host:x/app", u));

    // AMF0 round trip.
    media::Bytes b;
    amfWrite(b, Amf::str("connect"));
    amfWrite(b, Amf::num(1));
    amfWrite(b, Amf::object({{"app", Amf::str("live2")}, {"fpad", Amf::boolean_(false)}, {"n", Amf::null()}}));
    amfWrite(b, Amf::array({{"width", Amf::num(1920)}}));
    std::size_t pos = 0;
    Amf a, c, o, arr;
    CHECK(amfRead(b, pos, a) && a.string == "connect" && amfRead(b, pos, c) && c.number == 1);
    CHECK(amfRead(b, pos, o) && o.type == Amf::Object && o.get("app") && o.get("app")->string == "live2" && o.get("fpad")->type == Amf::Boolean &&
          o.get("n")->type == Amf::Null && !o.get("missing"));
    CHECK(amfRead(b, pos, arr) && arr.type == Amf::EcmaArray && arr.get("width")->number == 1920 && pos == b.size());
    media::Bytes cut(b.begin(), b.begin() + 5);
    pos = 0;
    CHECK(!amfRead(cut, pos, a));   // cut short: refused, not read past the end

    // FLV bodies.
    const auto v = flvVideo(true, false, {9, 9});
    CHECK(v.size() == 7 && v[0] == 0x17 && v[1] == 1 && v[5] == 9);
    CHECK(flvVideo(false, true, {})[0] == 0x27 && flvVideo(false, true, {})[1] == 0);
    const auto au = flvAudio(true, {0x11, 0x90});
    CHECK(au.size() == 4 && au[0] == 0xAF && au[1] == 0 && au[2] == 0x11);
}

static void testScenes() {
    std::printf("scenes\n");
    SceneCollection c;
    CHECK(c.scenes().size() == 1 && c.scenes()[0].name == "Scene" && c.current() == c.scenes()[0].id);
    const Id gaming = c.addScene("Gaming");
    CHECK(c.addScene("gaming") != gaming && c.scenes().back().name == "gaming 2");   // names are unique, any case
    CHECK(c.uniqueSceneName("  ") == "Scene 2");
    CHECK(!c.renameScene(gaming, "SCENE") && !c.renameScene(gaming, "   "));       // taken; empty
    CHECK(c.renameScene(gaming, " Just Chatting ") && c.scene(gaming)->name == "Just Chatting");

    // A source shown in two scenes is one source (captured once).
    const Id cam = c.addSource(SourceKind::Camera, "Webcam");
    const Id cam2 = c.addSource(SourceKind::Camera, "webcam");
    CHECK(c.source(cam2)->name == "webcam 2");
    Transform t;
    t.x = 100;
    t.width = 640;
    t.height = 360;
    const Id item = c.addItem(gaming, cam, t);
    CHECK(!item.empty());
    const Id copy = c.duplicateScene(gaming);
    CHECK(c.scene(copy)->name == "Just Chatting (copy)" && c.scene(copy)->items.size() == 1);
    CHECK(c.scene(copy)->items[0].source == cam && c.scene(copy)->items[0].id != item);
    CHECK(c.scenes()[2].id == copy);   // right after the original
    CHECK(c.unusedSources().size() == 1 && c.unusedSources()[0] == cam2);

    CHECK(c.moveScene(copy, -1) && c.scenes()[1].id == copy && !c.moveScene(c.scenes()[0].id, -1));
    CHECK(c.setCurrent(copy) && c.current() == copy);
    CHECK(c.removeScene(copy) && c.current() != copy && c.scene(c.current()) != nullptr);

    // Saved and read back.
    const std::string json = c.toJson();
    SceneCollection r;
    CHECK(r.fromJson(json));
    CHECK(r.scenes().size() == c.scenes().size() && r.sources().size() == 2);
    CHECK(r.scene(gaming) && r.scene(gaming)->items.size() == 1 && r.scene(gaming)->items[0].transform.width == 640 &&
          r.scene(gaming)->items[0].transform.x == 100);
    CHECK(r.current() == c.current());
    const Id fresh = r.addScene("New");
    for (auto& s : c.scenes()) CHECK(s.id != fresh);   // ids aren't reused

    // Only the last scene can't go; removing a source removes its items.
    r.removeSource(cam);
    CHECK(r.scene(gaming)->items.empty());
    while (r.scenes().size() > 1) r.removeScene(r.scenes().back().id);
    CHECK(!r.removeScene(r.scenes()[0].id));

    // Not a collection: left as it was.
    SceneCollection bad;
    CHECK(!bad.fromJson("{\"nope\":1}") && bad.scenes().size() == 1);
    CHECK(!bad.fromJson("not json"));
    // Kinds this version doesn't know are left out, not invented.
    CHECK(bad.fromJson(R"({"scenes":[{"id":"c1","name":"A","items":[{"source":"s1"},{"source":"s2"}]}],
                          "sources":[{"id":"s1","kind":"hologram"},{"id":"s2","kind":"image","name":"Logo"}]})"));
    CHECK(bad.sources().size() == 1 && bad.scenes()[0].items.size() == 1);
    CHECK(bad.addSource(SourceKind::Text, "x").substr(1) != "2");   // past the ids in the file
    CHECK(kindFromKey("app-audio") == SourceKind::ApplicationAudio && isAudioOnly(SourceKind::DesktopAudio) && !isAudioOnly(SourceKind::Window));
}

static void testRouting() {
    std::printf("routing\n");
    using namespace ncap::routing;
    AudioSource mic{"m", "Microphone", Kind::Input, "USB Mic", "", {}, Stream | Track1, false, 1.0f};
    AudioSource game{"g", "Minecraft", Kind::Application, "", "Minecraft.exe", {}, Stream | Track1 | Monitor, false, 1.0f};
    AudioSource spotify{"s", "Spotify", Kind::Application, "", "spotify.exe", {}, Monitor, false, 1.0f};
    AudioSource discord{"d", "Discord", Kind::Application, "", "discord.exe", {}, Monitor, false, 1.0f};
    const std::vector<PlayingApp> playing = {{"minecraft.exe", ""}, {"Spotify.exe", ""}, {"discord.exe", ""}, {"shellexperiencehost.exe", ""}};

    // The brief's case: Minecraft and the mic on stream; Spotify and Discord private. No warnings.
    auto w = analyse({mic, game, spotify, discord}, playing, "", true);
    CHECK(w.empty());

    // Adding whole desktop audio to the stream leaks Spotify and Discord, and doubles Minecraft.
    AudioSource desk{"k", "Desktop audio", Kind::Desktop, "", "", {}, Stream | Track1, false, 1.0f};
    w = analyse({mic, game, spotify, discord, desk}, playing, "", true);
    int leaks = 0, twice = 0;
    for (auto& x : w) {
        if (x.type == Warning::LeakThroughDesktop) ++leaks;
        if (x.type == Warning::CapturedTwice && x.app == "minecraft.exe") ++twice;
    }
    CHECK(leaks == 2 && twice == 1);
    CHECK(w[0].message.find("viewers will still hear it") != std::string::npos);

    // Desktop audio "except Spotify and Discord" (and except Minecraft, which has its own source): clean.
    desk.excluded = {"SPOTIFY.EXE", "discord.exe", "minecraft.exe"};
    CHECK(analyse({mic, game, spotify, discord, desk}, playing, "", true).empty());

    // A leak only counts on the device the desktop source captures.
    desk.excluded = {};
    desk.device = "Speakers";
    w = analyse({mic, game, spotify, discord, desk}, playing, "", true);
    CHECK(w.empty());

    // Muted or silent desktop audio doesn't leak.
    desk.device = "";
    desk.muted = true;
    CHECK(analyse({mic, game, spotify, discord, desk}, playing, "", true).empty());

    // Monitoring desktop audio on its own device feeds back.
    AudioSource deskMon{"k2", "Desktop audio", Kind::Desktop, "", "", {"spotify.exe", "discord.exe", "minecraft.exe"}, Monitor, false, 1.0f};
    w = analyse({deskMon}, playing, "", true);
    CHECK(w.size() == 1 && w[0].type == Warning::MonitorFeedback);
    CHECK(analyse({deskMon}, playing, "Headphones", true).empty());

    // Speakers for monitoring with a live mic: echo.
    w = analyse({mic, game}, playing, "Speakers", false);
    CHECK(w.size() == 1 && w[0].type == Warning::EchoOnMicrophone);

    // The second output: desktop audio on the Stream bus played onto the device it captures feeds back;
    // onto another device it doesn't; sharing the monitor's device is pointed out.
    AudioSource deskStream{"k3", "Desktop audio", Kind::Desktop, "Speakers", "", {"spotify.exe", "discord.exe", "minecraft.exe"}, Stream, false, 1.0f};
    w = analyse({deskStream}, playing, "Headphones", true, "speakers", Stream);
    CHECK(w.size() == 1 && w[0].type == Warning::OutputFeedback);
    CHECK(analyse({deskStream}, playing, "Headphones", true, "Line out", Stream).empty());
    CHECK(analyse({deskStream}, playing, "Headphones", true, "Speakers", Track2).empty());   // it isn't on Track 2
    w = analyse({mic, game}, playing, "Headphones", true, "headphones", Stream);
    CHECK(w.size() == 1 && w[0].type == Warning::OutputsShareDevice);
    CHECK(analyse({mic, game}, playing, "Headphones", true).empty());   // second output off

    // Presets.
    CHECK(applyPreset(Preset::StreamAndRecord, Kind::Input, Monitor) == (Stream | Track1 | Track2 | Monitor));
    CHECK(applyPreset(Preset::RecordOnly, Kind::Desktop, Stream | Track1 | Track3) == (Track1 | Track3));
    CHECK(applyPreset(Preset::StreamOnly, Kind::Application, Stream | Track1 | Track4) == Stream);
    CHECK(applyPreset(Preset::MonitorOnly, Kind::Application, Stream | Track1) == Monitor);
    Preset pr;
    CHECK(matchPreset(defaultBuses(Kind::Input), Kind::Input, pr) && pr == Preset::StreamAndRecord);
    CHECK(matchPreset(Track1 | Track4 | Monitor, Kind::Application, pr) && pr == Preset::RecordOnly);
    CHECK(!matchPreset(Stream | Track5, Kind::Application, pr));

    // Two sources for one app.
    AudioSource game2 = game;
    game2.id = "g2";
    w = analyse({game, game2}, playing, "", true);
    CHECK(w.size() == 1 && w[0].type == Warning::CapturedTwice && w[0].sources.size() == 2);

    CHECK(exeKey("C:\\Games\\Minecraft\\Minecraft.EXE") == "minecraft.exe");
    CHECK(describeRoute(game) == "Minecraft (application) → Stream · Track 1 · Monitor");
    CHECK(describeRoute(spotify) == "Spotify (application) → Monitor");
    AudioSource off = spotify;
    off.muted = true;
    CHECK(describeRoute(off) == "Spotify (application) → muted");
    CHECK(describeRoute(desk).find("Everything playing on the default output") == 0);
    // Defaults and labels; what a desktop source carries.
    CHECK(defaultBuses(Kind::Input) == (Stream | Track1 | Track2) && (defaultBuses(Kind::Application) & Monitor) == 0);
    CHECK(busLabel(Stream) == "Stream" && busLabel(Track5) == "Track 5" && busLabel(Monitor) == "Monitor");
    AudioSource everything{"e", "Desktop audio", Kind::Desktop, "", "", {"Spotify.exe"}, Stream, false, 1.0f};
    const auto carried = carriedApps(everything, {{"Minecraft.exe", ""}, {"spotify.exe", ""}, {"chrome.exe", "Headphones"}, {"discord.exe", ""}});
    CHECK(carried.size() == 2 && carried[0] == "discord.exe" && carried[1] == "minecraft.exe");
}

static void testDiagnostics() {
    std::printf("diagnostics\n");
    const std::string bullet = "\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2";
    CHECK(redact("connecting to rtmp://live.twitch.tv/app/live_123456789_AbCdEfGhIjKlMnOp now") ==
          "connecting to rtmp://live.twitch.tv/app/" + bullet + " now");
    CHECK(redact("rtmps://a.rtmps.youtube.com:443/live2/abcd-efgh-ijkl-mnop-qrst") == "rtmps://a.rtmps.youtube.com:443/live2/" + bullet);
    CHECK(redact("rtmp://example.com/live") == "rtmp://example.com/live");   // no key in it
    CHECK(redact("GET /x?user=cj&token=abc123&n=1") == "GET /x?user=cj&token=" + bullet + "&n=1");
    CHECK(redact("password=hunter2, ok") == "password=" + bullet + ", ok");
    CHECK(redact("Authorization: Bearer eyJhbGciOi.abc") == "Authorization: Bearer " + bullet);
    CHECK(redact("key sk_live_0123456789abcdef in text") == "key " + bullet + " in text");
    CHECK(redact("the key is MySecretKey99 ok", {"MySecretKey99"}) == "the key is " + bullet + " ok");
    CHECK(redact("monkey=banana") == "monkey=banana");   // only whole names
    CHECK(redact("nothing secret here") == "nothing secret here");

    Layout l;
    CHECK(l.order.size() == 4 && l.shows(Layout::Mixer));
    l.hide(Layout::Sources);
    CHECK(!l.shows(Layout::Sources) && l.order.size() == 3);
    float sum = 0;
    for (int p : l.order) sum += l.widths[(size_t)p];
    CHECK(sum > 0.999f && sum < 1.001f);
    l.show(Layout::Sources);
    CHECK(l.order.back() == Layout::Sources);
    l.move(Layout::Sources, -1);
    CHECK(l.order[2] == Layout::Sources);
    const float before = l.widths[(size_t)l.order[0]];
    l.resizeDivider(0, 0.05f);
    CHECK(l.widths[(size_t)l.order[0]] > before);
    l.resizeDivider(0, 5.0f);   // never squeezes the next panel away
    CHECK(l.widths[(size_t)l.order[1]] >= 0.08f - 1e-6f);
    const Layout r = Layout::fromJson(l.toJson());
    CHECK(r.order == l.order && r.dockHeight == l.dockHeight);
    {   // Responsive dock (suite 0.176): one row while every panel gets minW, rows when not.
        Layout d;   // Scenes 0.2, Sources 0.25, Mixer 0.35, Controls 0.2
        const auto wide = d.arrange(1400, 300, 8, 200);
        CHECK(!wide.wrapped && wide.rows == 1 && wide.boxes.size() == 4);
        CHECK(wide.boxes[0].x == 0 && wide.boxes[3].x + wide.boxes[3].w == 1400 && wide.boxes[2].w > wide.boxes[0].w);
        CHECK(wide.boxes[1].x == wide.boxes[0].w + 8);
        const auto mid = d.arrange(700, 400, 8, 200);   // Scenes would get about 138
        CHECK(mid.wrapped && mid.rows == 2 && mid.boxes.size() == 4);
        CHECK(mid.boxes[0].y == 0 && mid.boxes[1].y == 0 && mid.boxes[2].y > 0 && mid.boxes[3].y == mid.boxes[2].y);
        CHECK(mid.boxes[1].x + mid.boxes[1].w == 700 && mid.boxes[3].x + mid.boxes[3].w == 700);
        CHECK(mid.boxes[2].y + mid.boxes[2].h == 400 && mid.boxes[0].h + 8 + mid.boxes[2].h == 400);
        bool ordered = true;
        for (size_t i = 0; i < 4; ++i) ordered = ordered && mid.boxes[i].panel == d.order[i];
        CHECK(ordered);
        const auto thin = d.arrange(300, 800, 8, 200);   // one per row
        CHECK(thin.rows == 4 && thin.boxes[3].w == 300 && thin.boxes[3].y + thin.boxes[3].h == 800);
        d.show(Layout::Chat);   // five panels in 3 per row: 3 then 2
        const auto five = d.arrange(680, 300, 8, 200);
        CHECK(five.rows == 2 && five.boxes[2].y == 0 && five.boxes[3].y > 0);
        Layout one;
        one.order = {Layout::Scenes};
        one.normalise();
        const auto single = one.arrange(120, 200, 8, 200);   // a lone panel never wraps
        CHECK(!single.wrapped && single.boxes.size() == 1 && single.boxes[0].w == 120);
        CHECK(Layout{}.arrange(0, 100, 8, 200).boxes.empty());
    }
    const Layout junk = Layout::fromJson(R"({"order":[9,9,1,1],"widths":[1],"dockHeight":5})");
    CHECK(junk.order == std::vector<int>{1} && junk.dockHeight <= 0.8f && junk.widths.size() == (size_t)Layout::kPanels);
    // A layout saved before the Chat panel: its widths stay, Chat is hidden until shown.
    const Layout old = Layout::fromJson(R"({"order":[0,1,2,3],"widths":[0.1,0.4,0.3,0.2]})");
    CHECK(!old.shows(Layout::Chat) && old.widths.size() == (size_t)Layout::kPanels && old.widths[1] > 0.39f && old.widths[1] < 0.41f);
    Layout withChat = old;
    withChat.show(Layout::Chat);
    CHECK(withChat.shows(Layout::Chat) && withChat.order.back() == Layout::Chat && std::string(Layout::panelName(Layout::Chat)) == "Chat");
    Layout one;
    one.order = {Layout::Scenes};
    one.hide(Layout::Scenes);   // the last panel stays
    CHECK(one.order.size() == 1);
}

static std::string hexOf(const std::array<std::uint8_t, 32>& d) {
    static const char* h = "0123456789abcdef";
    std::string s;
    for (auto b : d) { s += h[b >> 4]; s += h[b & 15]; }
    return s;
}

static void testOAuth() {
    std::printf("oauth\n");
    namespace o = ncap::oauth;
    CHECK(hexOf(o::sha256("", 0)) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(hexOf(o::sha256("abc", 3)) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const std::string l = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";   // 56 bytes: needs a second block
    CHECK(hexOf(o::sha256(l.data(), l.size())) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    std::string m(1000, 'a');
    CHECK(hexOf(o::sha256(m.data(), m.size())) == "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3");
    // RFC 7636 appendix B.
    const std::uint8_t r[32] = {116, 24, 223, 180, 151, 153, 224, 37, 79, 250, 96, 125, 216, 173, 187, 186,
                                22, 212, 37, 77, 105, 214, 191, 240, 91, 88, 5, 88, 83, 132, 141, 121};
    CHECK(o::pkceVerifier(r) == "dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk");
    CHECK(o::pkceChallenge("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk") == "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM");
    const std::uint8_t b[] = {0xfb, 0xff};
    CHECK(o::base64url(b, 2) == "-_8" && o::base64url(b, 1) == "-w");
    CHECK(o::urlEncode("a b&c=d/é~") == "a%20b%26c%3Dd%2F%C3%A9~");
    CHECK(o::urlDecode("a+b%26c%3d") == "a b&c=");
    CHECK(o::form({{"scope", "channel:read:stream_key"}, {"x", "1"}}) == "scope=channel%3Aread%3Astream_key&x=1");
    auto q = o::parseQuery("code=4%2F0Ab&state=xyz&empty&scope=a+b");
    CHECK(q["code"] == "4/0Ab" && q["state"] == "xyz" && q.count("empty") && q["scope"] == "a b");

    auto c = o::parseClients(R"({"twitch":{"clientId":"abc"},"google":{"clientId":"g.apps","clientSecret":"s"}})");
    CHECK(c.twitch() && c.google() && c.twitchClientId == "abc" && c.googleClientSecret == "s");
    CHECK(!o::parseClients("not json").twitch() && !o::parseClients("{}").google());

    // Twitch device flow.
    auto d = o::parseDeviceCode(200, R"({"device_code":"dc","expires_in":1800,"interval":5,"user_code":"ABCDEFGH","verification_uri":"https://www.twitch.tv/activate?public=true&device-code=ABCDEFGH"})");
    CHECK(d.error.empty() && d.userCode == "ABCDEFGH" && d.interval == 5);
    CHECK(!o::parseDeviceCode(200, R"({"device_code":"dc","verification_uri":"https://evil.example/activate"})").error.empty());
    CHECK(!o::parseDeviceCode(400, R"({"status":400,"message":"invalid client"})").error.empty());
    auto pending = o::parseTokens(400, R"({"status":400,"message":"authorization_pending"})");
    CHECK(!pending.ok() && o::classifyPoll(pending) == o::Poll::Pending);
    CHECK(o::classifyPoll(o::parseTokens(400, R"({"status":400,"message":"invalid device code"})")) == o::Poll::Failed);
    auto tok = o::parseTokens(200, R"({"access_token":"at","expires_in":14400,"refresh_token":"rt","scope":["channel:read:stream_key"],"token_type":"bearer"})");
    CHECK(tok.ok() && tok.refresh == "rt" && tok.expiresIn == 14400 && o::classifyPoll(tok) == o::Poll::Done);
    CHECK(o::classifyPoll(o::parseTokens(0, "")) == o::Poll::Pending);   // a dropped connection: keep polling
    auto g = o::parseTokens(400, R"({"error":"invalid_grant","error_description":"Token has been expired or revoked."})");
    CHECK(!g.ok() && g.error == "invalid_grant");
    auto u = o::parseValidate(200, R"({"client_id":"abc","login":"nightowl","scopes":["channel:read:stream_key"],"user_id":"141981764","expires_in":5520838})");
    CHECK(u.valid && u.login == "nightowl" && u.userId == "141981764");
    CHECK(!o::parseValidate(401, R"({"status":401,"message":"invalid access token"})").valid);
    std::string msg;
    CHECK(o::parseTwitchKey(200, R"({"data":[{"stream_key":"live_44322889_a34ub37c8ajv98a0"}]})", msg) == "live_44322889_a34ub37c8ajv98a0");
    CHECK(o::parseTwitchKey(403, R"({"error":"Forbidden","status":403,"message":"Phone verification is required"})", msg).empty() &&
          msg == "Twitch: Phone verification is required");
    CHECK(o::parseTwitchKey(401, R"({"error":"Unauthorized","status":401,"message":"Invalid OAuth token"})", msg).empty() &&
          msg.find("Sign in again") != std::string::npos);

    // YouTube streams: the default first, non-RTMP ones left out.
    auto ys = o::parseYouTubeStreams(200, R"({"items":[
        {"snippet":{"title":"HLS"},"cdn":{"ingestionType":"hls","ingestionInfo":{"streamName":"h","ingestionAddress":"https://x"}}},
        {"snippet":{"title":"Other","isDefaultStream":false},"cdn":{"ingestionType":"rtmp","ingestionInfo":{"streamName":"k2","ingestionAddress":"rtmp://a.rtmp.youtube.com/live2","rtmpsIngestionAddress":"rtmps://a.rtmps.youtube.com/live2"}},"contentDetails":{"isReusable":true}},
        {"snippet":{"title":"Default stream key","isDefaultStream":true},"cdn":{"ingestionType":"rtmp","ingestionInfo":{"streamName":"k1","ingestionAddress":"rtmp://a.rtmp.youtube.com/live2","rtmpsIngestionAddress":"rtmps://a.rtmps.youtube.com/live2"}},"contentDetails":{"isReusable":true}}]})", msg);
    CHECK(ys.size() == 2 && ys[0].key == "k1" && ys[0].isDefault && ys[0].rtmps == "rtmps://a.rtmps.youtube.com/live2" && ys[1].key == "k2");
    CHECK(o::parseYouTubeStreams(200, R"({"items":[]})", msg).empty());
    CHECK(o::parseYouTubeStreams(403, R"({"error":{"code":403,"message":"The user is not enabled for live streaming."}})", msg).empty() &&
          msg.find("not enabled for live streaming") != std::string::npos);

    CHECK(o::parseYouTubeChannel(200, R"({"items":[{"id":"UC1","snippet":{"title":"Night Owl"}}]})") == "Night Owl");
    CHECK(o::parseYouTubeChannel(200, R"({"items":[]})").empty());
    // Google's sign-in and the loopback redirect.
    o::Endpoints e;
    const std::string url = o::googleAuthUrl(e, c, "http://127.0.0.1:50123/", "st8", "chal");
    CHECK(url.rfind("https://accounts.google.com/o/oauth2/v2/auth?client_id=g.apps&redirect_uri=http%3A%2F%2F127.0.0.1%3A50123%2F", 0) == 0);
    CHECK(url.find("code_challenge_method=S256") != std::string::npos && url.find("youtube.readonly") != std::string::npos);
    auto rd = o::parseRedirect("GET /?state=st8&code=4%2F0AbC&scope=x HTTP/1.1", "st8");
    CHECK(rd.isCallback && rd.stateOk && rd.code == "4/0AbC");
    rd = o::parseRedirect("GET /?state=other&code=4%2F0AbC HTTP/1.1", "st8");
    CHECK(rd.isCallback && !rd.stateOk && rd.code.empty() && rd.error == "state_mismatch");
    rd = o::parseRedirect("GET /?error=access_denied&state=st8 HTTP/1.1", "st8");
    CHECK(rd.code.empty() && rd.error == "access_denied");
    CHECK(!o::parseRedirect("GET /favicon.ico HTTP/1.1", "st8").isCallback);
    CHECK(!o::parseRedirect("POST /?code=a&state=st8 HTTP/1.1", "st8").isCallback);
}

static void testPointer() {
    std::printf("pointer\n");
    namespace pt = ncap::pointer;
    pt::Style s;
    CHECK(!s.on && pt::fromJson(pt::toJson(s)) == s);
    s.on = true;
    s.size = 80;
    s.colour = {255, 0, 0, 255};
    CHECK(pt::fromJson(pt::toJson(s)) == s);
    CHECK(pt::fromJson(R"({"size":9999,"strength":-5,"colour":"nope","on":"yes"})").size == 240);
    CHECK(pt::fromJson(R"({"size":9999,"strength":-5})").strength == 0 && !pt::fromJson("junk").on);

    // A 1920x1080 display at desktop (1920, 0), shown at half size at (100, 50).
    ncap::Transform t;
    t.x = 100;
    t.y = 50;
    t.width = 960;
    t.height = 540;
    float cx = 0, cy = 0, sc = 0;
    CHECK(pt::toCanvas(t, 1920, 1080, 1920, 0, 1920, 1080, 1920 + 960, 540, cx, cy, sc) && near(cx, 580) && near(cy, 320) && near(sc, 0.5f));
    CHECK(!pt::toCanvas(t, 1920, 1080, 1920, 0, 1920, 1080, 100, 540, cx, cy, sc));   // on another monitor
    CHECK(pt::toCanvas(t, 1920, 1080, 1920, 0, 1920, 1080, 1920, 0, cx, cy, sc) && near(cx, 100) && near(cy, 50));
    // Cropped: the left 480 pixels cut off; the item is the rest at its own size.
    ncap::Transform c;
    c.cropLeft = 480;
    CHECK(!pt::toCanvas(c, 1920, 1080, 0, 0, 1920, 1080, 100, 100, cx, cy, sc));
    CHECK(pt::toCanvas(c, 1920, 1080, 0, 0, 1920, 1080, 480, 0, cx, cy, sc) && near(cx, 0) && near(cy, 0) && near(sc, 1));
    // Mirrored left-right.
    ncap::Transform m;
    m.flipH = true;
    CHECK(pt::toCanvas(m, 1920, 1080, 0, 0, 1920, 1080, 0, 0, cx, cy, sc) && near(cx, 1920) && near(cy, 0));
    // Rotated 90 degrees about its centre: the top-left corner goes to the top right.
    ncap::Transform r;
    r.width = 1000;
    r.height = 1000;
    r.rotation = 90;
    CHECK(pt::toCanvas(r, 1000, 1000, 0, 0, 1000, 1000, 0, 0, cx, cy, sc) && near(cx, 1000) && near(cy, 0));
    // A picture at a different size from its area (scaled capture).
    CHECK(pt::toCanvas(ncap::Transform{}, 960, 540, 0, 0, 1920, 1080, 1920 - 2, 1080 - 2, cx, cy, sc) && near(cx, 959, 0.1f) && near(cy, 539, 0.1f));

    // Rings: grow and fade, then gone; at most 16 kept; pruned.
    const pt::RingLook a = pt::ringAt(s, 0), b = pt::ringAt(s, pt::kRingMs / 2), z = pt::ringAt(s, pt::kRingMs);
    CHECK(near(a.diameter, 40) && a.alpha > 0.85f && b.diameter > a.diameter && b.alpha < a.alpha && z.alpha == 0);
    pt::Rings rings;
    for (int i = 0; i < 20; ++i) rings.press(1000 + i, (float)i, 0, i % 2);
    CHECK(rings.all().size() == 16 && rings.all().front().x == 4);
    rings.prune(1000 + 19 + pt::kRingMs);
    CHECK(rings.all().empty());
    // Pictures: the disc full in the middle and clear at the corners; the ring clear in the middle and full on its band.
    const auto disc = pt::discPixels(64), ring = pt::ringPixels(64);
    CHECK(disc.size() == 64 * 64 * 4 && disc[(32 * 64 + 32) * 4 + 3] == 255 && disc[3] == 0);
    CHECK(ring[(32 * 64 + 32) * 4 + 3] == 0 && ring[(32 * 64 + 4) * 4 + 3] > 200 && ring[3] == 0);

    // Kept on a scene item, and copied with the collection.
    ncap::SceneCollection col;
    const ncap::Id sc0 = col.addScene("S");
    const ncap::Id src = col.addSource(ncap::SourceKind::Display, "Display", "{}");
    const ncap::Id it = col.addItem(sc0, src);
    CHECK(col.setItemPointer(sc0, it, s));
    ncap::SceneCollection back;
    CHECK(back.fromJson(col.toJson()) && back.item(sc0, it) && back.item(sc0, it)->pointer == s);
}

static void testLive() {
    std::printf("live\n");
    namespace lv = ncap::live;
    lv::Stamp s;
    CHECK(lv::parseStamp("2026-11-22T19:00", s) && s.year == 2026 && s.month == 11 && s.day == 22 && s.hour == 19 && s.minute == 0);
    CHECK(lv::parseStamp("2026-11-22 07:05", s) && s.hour == 7 && s.minute == 5);
    CHECK(!lv::parseStamp("2026-02-29T10:00", s) && lv::parseStamp("2028-02-29T10:00", s));
    CHECK(!lv::parseStamp("2026-11-22T24:00", s) && !lv::parseStamp("2026-11-22T19:00x", s) && !lv::parseStamp("", s) && !lv::parseStamp("nope", s));
    CHECK(lv::parseStamp("2026-11-22T19:00", s) && lv::stampText(s) == "2026-11-22T19:00");
    CHECK(lv::stampWords(s) == "Sun 22 Nov, 19:00");
    CHECK(lv::weekday(1970, 1, 1) == 4 && lv::weekday(2000, 1, 1) == 6 && lv::weekday(1969, 12, 31) == 3 && lv::weekday(2026, 11, 18) == 3);
    CHECK(lv::civilMs(1970, 1, 1, 0, 0) == 0 && lv::civilMs(1970, 1, 2, 0, 0) == 86400000LL);
    CHECK(lv::stampMs(s) - lv::civilMs(2026, 11, 22, 18, 59, 30) == 30000);
    CHECK(lv::stampText(lv::addMinutes(s, 300)) == "2026-11-23T00:00");
    CHECK(lv::stampText(lv::addMinutes(s, -19 * 60 - 1)) == "2026-11-21T23:59");
    lv::Stamp y{2026, 12, 31, 23, 30};
    CHECK(lv::stampText(lv::addMinutes(y, 45)) == "2027-01-01T00:15");
    CHECK(lv::timelapseWords(2, 30) == "An hour becomes 1 min (60\u00D7 faster)" && lv::timelapseWords(10, 60) == "An hour becomes 6 s (600\u00D7 faster)");
    CHECK(lv::timelapseWords(0, 30).empty() && lv::timelapseFrame(4.9, 5) == 0 && lv::timelapseFrame(5.0, 5) == 1 && lv::timelapseFrame(1, 0) == -1);
    CHECK(lv::durationWords(40) == "40 s" && lv::durationWords(725) == "12 min 5 s" && lv::durationWords(120) == "2 min" && lv::durationWords(5040) == "1 h 24 min" && lv::durationWords(-3) == "0 s");

    // A report: samples bucketed every 5 s, scene times, destinations adding up, and a JSON round trip.
    lv::Collector c;
    c.begin(s, "Starting soon");
    for (int t = 1; t <= 12; ++t) {
        if (t == 4) c.scene(t, "Gameplay");
        if (t == 9) c.scene(t, "Starting soon");
        c.sample(t, 6000, t >= 10 ? 3 : 0);
    }
    c.scene(10, "Starting soon");   // the same: nothing
    c.destination({"Twitch", 10, 6000, 2, 1});
    c.destination({"Twitch", 2, 3000, 1, 0});
    c.setRecorded();
    const lv::Report r = c.finish(12);
    CHECK(!c.running());
    CHECK(r.seconds == 12 && r.dropped == 3 && r.recorded);
    CHECK(r.kbps.size() == 3 && std::abs(r.kbps[0] - 6000) < 1);
    CHECK(r.scenes.size() == 2 && r.scenes[0].first == "Starting soon" && std::abs(r.scenes[0].second - 7) < 0.01 && std::abs(r.scenes[1].second - 5) < 0.01);
    CHECK(r.changes.size() == 3 && r.changes[1].first == 4 && r.changes[1].second == "Gameplay");
    CHECK(r.destinations.size() == 1 && r.destinations[0].seconds == 12 && std::abs(r.destinations[0].averageKbps - 5500) < 1 && r.destinations[0].dropped == 3 &&
          r.destinations[0].reconnects == 1);
    lv::Report back;
    CHECK(lv::fromJson(lv::toJson(r), back));
    CHECK(back.started == "2026-11-22T19:00" && back.seconds == 12 && back.kbps.size() == 3 && back.scenes.size() == 2 && back.changes.size() == 3 &&
          back.destinations.size() == 1 && back.destinations[0].name == "Twitch" && back.recorded && back.dropped == 3);
    CHECK(!back.writing.any);
    // Writing Studio during a stream (0.13): words from where it began, a new day carrying on, chapters, sprints.
    {
        lv::Collector w;
        w.writing(500, "Chapter 1");   // nothing: not running
        w.begin(s, "Writing");
        w.writing(1200, "Chapter 3");
        w.writing(1450, "Chapter 3");
        w.writing(1600, "Chapter 4");
        w.writing(30, "Chapter 4");    // midnight: today starts again
        w.sprint(320);
        w.sprint(-5);
        const lv::Report wr = w.finish(60);
        CHECK(wr.writing.any && wr.writing.words == 430 && wr.writing.chapters == std::vector<std::string>({"Chapter 3", "Chapter 4"}) &&
              wr.writing.sprints == 2 && wr.writing.sprintWords == 320);
        lv::Report wb;
        CHECK(lv::fromJson(lv::toJson(wr), wb) && wb.writing == wr.writing);
    }
    CHECK(!lv::fromJson("{}", back) && !lv::fromJson("nope", back) && !lv::fromJson(R"({"started":"tomorrow"})", back));
    CHECK(lv::fromJson(R"({"started":"2026-11-22T19:00","kbps":[1,"x",-5],"scenes":[{"name":"A","seconds":-1}]})", back) && back.kbps.size() == 2 &&
          back.kbps[1] == 0 && back.scenes.size() == 1 && back.scenes[0].second == 0);
}

static void testTransitions() {
    std::printf("transitions\n");
    namespace t = ncap::transition;
    auto near = [](float a, float b) { return std::fabs(a - b) < 1e-3f; };
    for (auto e : {t::Easing::Linear, t::Easing::EaseInOut, t::Easing::EaseOut}) {
        CHECK(near(t::ease(e, 0), 0) && near(t::ease(e, 1), 1) && near(t::ease(e, -1), 0) && near(t::ease(e, 2), 1));
        float prev = 0;
        bool rising = true;
        for (int i = 1; i <= 100; ++i) {
            const float v = t::ease(e, i / 100.0f);
            rising = rising && v >= prev - 1e-6f;
            prev = v;
        }
        CHECK(rising);
    }
    CHECK(near(t::ease(t::Easing::EaseInOut, 0.5f), 0.5f) && t::ease(t::Easing::EaseOut, 0.5f) > 0.5f);
    // Slide left: the new scene comes from the right, the old one leaves to the left.
    auto o = t::offsets(t::Kind::Slide, t::Direction::Left, 0, 1920, 1080);
    CHECK(near(o.toX, 1920) && near(o.fromX, 0) && near(o.toY, 0));
    o = t::offsets(t::Kind::Slide, t::Direction::Left, 0.5f, 1920, 1080);
    CHECK(near(o.toX, 960) && near(o.fromX, -960));
    o = t::offsets(t::Kind::Slide, t::Direction::Left, 1, 1920, 1080);
    CHECK(near(o.toX, 0) && near(o.fromX, -1920));
    o = t::offsets(t::Kind::Swipe, t::Direction::Down, 0.25f, 1920, 1080);   // swipe: the old one stays put
    CHECK(near(o.toY, -810) && near(o.fromY, 0) && near(o.fromX, 0));
    o = t::offsets(t::Kind::Slide, t::Direction::Up, 0.5f, 1920, 1080);
    CHECK(near(o.toY, 540) && near(o.fromY, -540));
    // Luma patterns: the right size, the ends where they should be.
    auto h = t::pattern(t::Pattern::Horizontal, 64, 36);
    CHECK(h.size() == 64u * 36u && h[0] == 0 && h[63] == 255 && h[35 * 64] == 0);
    auto c = t::pattern(t::Pattern::Circle, 65, 37);
    CHECK(c[18 * 65 + 32] == 0 && c[0] == 255);
    auto k = t::pattern(t::Pattern::Clock, 65, 65);
    CHECK(k[0 * 65 + 33] < 8 && k[32 * 65 + 64] > 55 && k[32 * 65 + 64] < 72 && k[64 * 65 + 32] > 120 && k[64 * 65 + 32] < 136);
    auto b = t::pattern(t::Pattern::Blinds, 81, 2);
    CHECK(b[0] == 0 && b[10] == 0 && b[9] > 200);
    CHECK(t::pattern(t::Pattern::Diagonal, 0, 10).empty());
    // The luma wipe shows nothing at 0 and everything at 1, whatever the softness.
    for (float soft : {0.0f, 0.1f, 0.5f})
        for (float l : {0.0f, 0.3f, 1.0f}) {
            CHECK(near(t::lumaAlpha(l, 0, soft, false), 0));
            CHECK(near(t::lumaAlpha(l, 1, soft, false), 1));
        }
    CHECK(t::lumaAlpha(0.1f, 0.5f, 0.1f, false) > 0.99f && t::lumaAlpha(0.9f, 0.5f, 0.1f, false) < 0.01f);
    CHECK(t::lumaAlpha(0.9f, 0.5f, 0.1f, true) > 0.99f);   // inverted: the far end first
    // Settings round trip; junk keeps the defaults.
    t::Settings s;
    s.kind = t::Kind::LumaWipe;
    s.durationMs = 750;
    s.pattern = t::Pattern::Clock;
    s.direction = t::Direction::Up;
    s.invert = true;
    const t::Settings r = t::fromJson(t::toJson(s));
    CHECK(r.kind == t::Kind::LumaWipe && r.durationMs == 750 && r.pattern == t::Pattern::Clock && r.direction == t::Direction::Up && r.invert);
    t::Settings st;
    st.kind = t::Kind::Stinger;
    st.stingerFile = "C:\\stinger.mp4";
    st.cutMs = 700;
    const t::Settings st2 = t::fromJson(t::toJson(st));
    CHECK(st2.kind == t::Kind::Stinger && st2.stingerFile == "C:\\stinger.mp4" && st2.cutMs == 700);
    CHECK(t::shaderSource("float4 transition(float2 uv, float p) { return 1; }").find("float4 ps(") != std::string::npos);
    CHECK(t::exampleShader().find("float4 transition(float2 uv, float progress)") != std::string::npos);
    const t::Settings bad = t::fromJson(R"({"kind":"explode","durationMs":999999,"softness":3})");
    CHECK(bad.kind == t::Kind::Fade && bad.durationMs == 10000 && near(bad.softness, 0.5f));
}

static void testNesting() {
    std::printf("nesting\n");
    SceneCollection c;
    const Id a = c.current(), b = c.addScene("Camera"), d = c.addScene("Overlay");
    const Id sb = c.sceneSource(b);
    CHECK(!sb.empty() && c.sceneSource(b) == sb && c.source(sb)->kind == SourceKind::Scene && SceneCollection::nestedScene(*c.source(sb)) == b);
    CHECK(c.sceneSource("nope").empty());
    CHECK(!c.addItem(a, sb).empty());                       // Camera inside Scene
    const Id sa = c.sceneSource(a);
    CHECK(c.addItem(b, sa).empty());                        // Scene inside Camera would loop
    CHECK(c.addItem(a, sa).empty());                        // a scene inside itself
    const Id sd = c.sceneSource(d);
    CHECK(!c.addItem(b, sd).empty());                       // Overlay inside Camera
    CHECK(c.wouldLoop(d, a) && !c.wouldLoop(a, d));         // Scene shows Camera shows Overlay
    CHECK(c.addItem(d, sa).empty());
    CHECK(c.unusedSources().size() == 1 && c.unusedSources()[0] == sa);   // Scene's own source isn't shown anywhere
    // Removing a scene removes the source that showed it, and its items elsewhere.
    CHECK(c.removeScene(b));
    CHECK(!c.source(sb) && c.scene(a)->items.empty());
    // Duplicating an item: its own transform, the same source.
    const Id img = c.addSource(SourceKind::Colour, "Red");
    Transform t;
    t.x = 100;
    const Id i1 = c.addItem(a, img, t);
    const Id i2 = c.duplicateItem(a, i1);
    CHECK(!i2.empty() && i2 != i1 && c.item(a, i2)->source == img && c.item(a, i2)->transform.x == 124);
    CHECK(c.scene(a)->items.size() == 2 && c.scene(a)->items[1].id == i2);
    // Survives a save.
    const Id sd2 = c.sceneSource(d);
    c.addItem(a, sd2);
    SceneCollection r;
    CHECK(r.fromJson(c.toJson()) && r.wouldLoop(d, a) && SceneCollection::nestedScene(*r.source(sd2)) == d);
}

static void testSourceUtil() {
    std::printf("source helpers\n");
    namespace su = ncap::sourceutil;
    su::Rgba c;
    CHECK(su::parseColour("#FF8000", c) && c.r == 255 && c.g == 128 && c.b == 0 && c.a == 255);
    CHECK(su::parseColour(" 00ff0080 ", c) && c.g == 255 && c.a == 128);
    CHECK(su::parseColour("#abc", c) && c.r == 0xAA && c.b == 0xCC);
    CHECK(!su::parseColour("#12345", c) && !su::parseColour("red", c) && !su::parseColour("", c));
    CHECK(su::colourText({255, 128, 0, 255}) == "#FF8000" && su::colourText({0, 0, 0, 128}) == "#00000080");
    su::Placement p;
    CHECK(su::parsePlacement("120, 80, 640, 360", p) && p.hasX && p.hasY && p.hasSize && p.x == 120 && p.h == 360);
    CHECK(su::parsePlacement("10 -20.5", p) && !p.hasSize && p.y == -20.5f);
    CHECK(su::parsePlacement("- 300", p) && !p.hasX && p.hasY && p.y == 300);
    CHECK(!su::parsePlacement("1, 2, 3", p) && !su::parsePlacement("1, 2, 0, 5", p) && !su::parsePlacement("a, b", p) && !su::parsePlacement("5", p));
    Transform t;
    t.x = 12.34f;
    t.y = 5;
    CHECK(su::placementText(t, 1920, 1080) == "12.3, 5, 1920, 1080");
    t.width = 640;
    t.height = 360;
    CHECK(su::placementText(t, 1920, 1080) == "12.3, 5, 640, 360");
    float d = 0;
    CHECK(su::parseDegrees("45", d) && d == 45);
    CHECK(su::parseDegrees("270\xC2\xB0", d) && d == -90);
    CHECK(su::parseDegrees("-540", d) && d == 180);
    CHECK(!su::parseDegrees("north", d));
    auto o = su::slideOrder({"img10.png", "img2.png", "Img1.png", "b.jpg", "a.jpg"}, false, 0);
    CHECK(o.size() == 5 && o[0] == "a.jpg" && o[1] == "b.jpg" && o[2] == "Img1.png" && o[3] == "img2.png" && o[4] == "img10.png");
    auto s1 = su::slideOrder({"1", "2", "3", "4", "5", "6"}, true, 42), s2 = su::slideOrder({"6", "5", "4", "3", "2", "1"}, true, 42);
    CHECK(s1 == s2 && s1 != su::slideOrder({"1", "2", "3", "4", "5", "6"}, false, 0));
    CHECK(su::isImageFile("x.PNG") && su::isImageFile("a.b.jpeg") && !su::isImageFile("notes.txt") && !su::isImageFile("png"));
    CHECK(su::isMediaFile("clip.MP4") && su::isMediaFile("song.flac") && !su::isMediaFile("a.png") && !su::isMediaFile("mp4"));
    CHECK(su::clockText(65) == "1:05" && su::clockText(3723) == "1:02:03" && su::clockText(-3) == "0:00");
    CHECK(hasSound(SourceKind::Media) && hasSound(SourceKind::InputAudio) && !hasSound(SourceKind::Image));
    CHECK(su::gifDelayMs(0) == 100 && su::gifDelayMs(1) == 100 && su::gifDelayMs(4) == 40);
    CHECK(kindFromKey("slideshow") == SourceKind::Slideshow && std::string(kindKey(SourceKind::Slideshow)) == "slideshow");
}

static void testSceneFiles() {
    std::printf("scene folders and files\n");
    SceneCollection c;
    const Id a = c.current(), b = c.addScene("Starting soon"), d = c.addScene("Gameplay"), e = c.addScene("Ending");
    CHECK(c.setSceneFolder(b, " Breaks ") && c.scene(b)->folder == "Breaks");
    CHECK(c.setSceneFolder(e, "Breaks"));
    // Folders keep their scenes together: Ending moved up next to Starting soon.
    std::vector<Id> order;
    for (auto& s : c.scenes()) order.push_back(s.id);
    CHECK(order.size() == 4 && order[2] == b && order[3] == e);
    CHECK(c.setSceneFolder(b, "") && c.scene(b)->folder.empty() && c.scenes().back().id == b);
    SceneCollection r;
    CHECK(r.fromJson(c.toJson()) && r.scene(e)->folder == "Breaks");
    // Export: the scene, a scene inside it, their sources; nothing else.
    const Id cam = c.addSource(SourceKind::Camera, "Face cam", R"({"device":"x"})");
    const Id img = c.addSource(SourceKind::Image, "Logo", R"({"file":"C:\\logo.png"})");
    const Id other = c.addSource(SourceKind::Display, "Display 1");
    Transform t;
    t.x = 960;
    t.y = 540;
    t.width = 480;
    t.height = 270;
    c.addItem(d, cam, t);
    c.addItem(e, img);
    c.addItem(d, c.sceneSource(e));
    c.addItem(a, other);
    const std::string file = c.exportScene(d);
    CHECK(file.find("Face cam") != std::string::npos && file.find("Logo") != std::string::npos && file.find("Display 1") == std::string::npos);
    CHECK(c.exportScene("nope").empty());
    {   // 0.11: sound muted while a scene is live; kept in the file, dropped with its source, sound sources only.
        SceneCollection m;
        const Id sc = m.current();
        const Id mic = m.addSource(SourceKind::InputAudio, "Mic", "{}");
        const Id pic = m.addSource(SourceKind::Image, "Pic", "{}");
        CHECK(m.setSceneMute(sc, mic, true) && m.scene(sc)->mutes.size() == 1);
        CHECK(m.setSceneMute(sc, mic, true) && m.scene(sc)->mutes.size() == 1);   // not twice
        CHECK(!m.setSceneMute(sc, pic, true) && !m.setSceneMute("nope", mic, true));
        SceneCollection back;
        CHECK(back.fromJson(m.toJson()) && back.scene(sc) && back.scene(sc)->mutes == std::vector<Id>{mic});
        CHECK(m.setSceneMute(sc, mic, false) && m.scene(sc)->mutes.empty());
        m.setSceneMute(sc, mic, true);
        m.removeSource(mic);
        CHECK(m.scene(sc)->mutes.empty());
    }
    // Import into another collection at 1280x720: new ids, names kept (or made unique), nesting rewired, scaled.
    SceneCollection other2;
    other2.canvasWidth = 1280;
    other2.canvasHeight = 720;
    other2.addScene("Gameplay");
    std::string err;
    bool scaled = false;
    const Id got = other2.importScene(file, err, &scaled);
    CHECK(!got.empty() && err.empty() && scaled);
    const Scene* g = other2.scene(got);
    CHECK(g && g->name == "Gameplay 2" && g->items.size() == 2);
    CHECK(std::fabs(g->items[0].transform.x - 640) < 0.01f && std::fabs(g->items[0].transform.width - 320) < 0.01f);
    const Source* nested = other2.source(g->items[1].source);
    CHECK(nested && nested->kind == SourceKind::Scene && other2.scene(SceneCollection::nestedScene(*nested)) &&
          other2.scene(SceneCollection::nestedScene(*nested))->name == "Ending");
    // Importing twice: everything new again, nothing shared with the first copy. (The first copy's
    // source is noted first: importing adds scenes, which can move the ones already there.)
    const Id firstSource = g->items[0].source;
    const Id got2 = other2.importScene(file, err);
    CHECK(!got2.empty() && got2 != got && other2.scene(got2)->items[0].source != firstSource);
    CHECK(other2.importScene("{\"format\":\"something\"}", err).empty() && !err.empty());
    CHECK(other2.importScene("not json", err).empty());
}

static void testGroups() {
    std::printf("groups\n");
    SceneCollection c;
    const Id sc = c.current();
    const Id a = c.addSource(SourceKind::Image, "Logo"), b = c.addSource(SourceKind::Text, "Title"), d = c.addSource(SourceKind::Camera, "Cam");
    Transform ta, tb;
    ta.x = 100;
    ta.y = 50;
    tb.x = 300;
    tb.y = 60;
    tb.width = 400;
    tb.height = 100;
    const Id ia = c.addItem(sc, a, ta), ib = c.addItem(sc, b, tb), id = c.addItem(sc, d);
    std::string err;
    CHECK(c.groupItems(sc, {ia}, err).empty() && !err.empty());
    const Id g = c.groupItems(sc, {ia, ib}, err);
    CHECK(!g.empty() && c.isGroupItem(sc, g) && !c.isGroupItem(sc, id));
    CHECK(c.scene(sc)->items.size() == 2 && c.scene(sc)->items[0].id == g && c.scene(sc)->items[1].id == id);
    const Id inner = SceneCollection::nestedScene(*c.source(c.item(sc, g)->source));
    CHECK(c.scene(inner)->folder == "Groups" && c.scene(inner)->items.size() == 2 && c.scene(inner)->items[1].transform.x == 300);
    // Move and halve the group, then put the camera in it: it keeps showing where it was.
    Transform gt;
    gt.x = 960;
    gt.y = 540;
    gt.width = 960;
    gt.height = 540;
    CHECK(c.setTransform(sc, g, gt));
    Transform cam;
    cam.x = 1200;
    cam.y = 600;
    cam.width = 200;
    cam.height = 100;
    c.setTransform(sc, id, cam);
    CHECK(c.addToGroup(sc, g, id, err));
    const SceneItem& moved = c.scene(inner)->items.back();
    CHECK(std::fabs(moved.transform.x - 480) < 0.01f && std::fabs(moved.transform.width - 400) < 0.01f);
    // Ungroup: everything back where it showed.
    CHECK(c.ungroup(sc, g, err));
    CHECK(c.scene(sc)->items.size() == 3 && !c.scene(inner));
    const SceneItem* back = c.item(sc, ib);
    CHECK(back && std::fabs(back->transform.x - (960 + 150)) < 0.01f && std::fabs(back->transform.width - 200) < 0.01f);
    const SceneItem* camBack = c.item(sc, id);
    CHECK(camBack && std::fabs(camBack->transform.x - 1200) < 0.01f && std::fabs(camBack->transform.width - 200) < 0.01f);
    // A rotated group can't be undone exactly: refused.
    const Id g2 = c.groupItems(sc, {ia, ib}, err);
    Transform rot;
    rot.rotation = 15;
    c.setTransform(sc, g2, rot);
    CHECK(!c.ungroup(sc, g2, err) && !err.empty() && c.isGroupItem(sc, g2));
}

namespace dsptest {
std::vector<float> sine(float hz, float amp, std::size_t frames, float phase = 0) {
    std::vector<float> v(frames * 2);
    for (std::size_t i = 0; i < frames; ++i) v[i * 2] = v[i * 2 + 1] = amp * std::sin(phase + 2 * 3.14159265f * hz * (float)i / 48000.0f);
    return v;
}
std::vector<float> noise(float amp, std::size_t frames, unsigned seed = 1) {
    std::vector<float> v(frames * 2);
    for (auto& x : v) {
        seed = seed * 1664525u + 1013904223u;
        x = amp * ((float)(seed >> 8) / 8388608.0f - 1.0f);
    }
    return v;
}
float rms(const std::vector<float>& v, std::size_t from, std::size_t to, int ch = 0) {
    double s = 0;
    for (std::size_t i = from; i < to; ++i) s += (double)v[i * 2 + (std::size_t)ch] * v[i * 2 + (std::size_t)ch];
    return (float)std::sqrt(s / (double)std::max<std::size_t>(1, to - from));
}
void run(ncap::dsp::Processor& p, std::vector<float>& v) {
    for (std::size_t at = 0; at < v.size() / 2; at += 480) p.process(v.data() + at * 2, std::min<std::size_t>(480, v.size() / 2 - at));
}
}  // namespace dsptest


static void testBorder() {
    std::printf("border\n");
    using namespace ncap::border;
    // Distances: the centre is inside, an edge is 0, a rounded corner's outside is outside.
    CHECK(near(distance(50, 25, 100, 50, 0), -25, 1e-4));
    CHECK(near(distance(100, 25, 100, 50, 0), 0, 1e-4));
    CHECK(near(distance(0, 0, 100, 50, 0), 0, 1e-4));
    CHECK(distance(0.5f, 0.5f, 100, 50, 20) > 5);           // cut off by a 20 px corner
    CHECK(near(distance(20, 0, 100, 50, 20), 0, 1e-4));     // where the corner's curve meets the top edge
    CHECK(near(distance(25, 25, 50, 50, 25), -25, 1e-4));   // a circle: its centre is a radius in
    CHECK(near(distance(50, 25, 50, 50, 25), 0, 1e-4));
    CHECK(near(distance(25 + 25 / std::sqrt(2.0f), 25 + 25 / std::sqrt(2.0f), 50, 50, 25), 0, 1e-3));
    CHECK(coverage(-3) == 1 && coverage(3) == 0 && near(coverage(0), 0.5f, 1e-6));
    Style s;
    s.roundness = 100;
    CHECK(near(radius(s, 200, 100), 50, 1e-4));
    s.roundness = 50;
    CHECK(near(radius(s, 200, 100), 25, 1e-4));

    // JSON: kept, and clamped when it's out of range or nonsense.
    Style a = presets()[1].style;
    CHECK(fromJson(toJson(a)) == a);
    Style b = fromJson(R"({"on":true,"width":500,"roundness":-4,"colour":"#ff000080","glow":"x","offsetX":-999,"colour2":"nope"})");
    CHECK(b.on && b.width == 60 && b.roundness == 0 && b.colour.r == 255 && b.colour.a == 128 && b.glow == 0 && b.offsetX == -60 && b.colour2.b == 255);
    CHECK(!fromJson("[]").on);

    // Gradient: one colour at one end, the other at the other.
    Style g;
    g.gradient = true;
    g.colour = {255, 0, 0, 255};
    g.colour2 = {0, 0, 255, 255};
    g.angle = 0;
    CHECK(ringColour(g, 0, 50, 200, 100).r == 255 && ringColour(g, 200, 50, 200, 100).b == 255);
    CHECK(ringColour(g, 100, 50, 200, 100).r == 128 || ringColour(g, 100, 50, 200, 100).r == 127);
    g.angle = 90;   // top to bottom
    CHECK(ringColour(g, 100, 0, 200, 100).r == 255 && ringColour(g, 100, 100, 200, 100).b == 255);

    // The picture: the ring round the outside, the item's own area clear; a glow round that.
    Style r;
    r.on = true;
    r.width = 4;
    r.roundness = 0;
    int w = 0, h = 0;
    auto px = render(r, 40, 20, w, h);
    CHECK(margin(r) == 4 && w == 48 && h == 28 && px.size() == 48u * 28 * 4);
    auto at = [&](int x, int y) { return &px[((size_t)y * (size_t)w + (size_t)x) * 4]; };
    CHECK(at(1, 14)[3] == 255 && at(1, 14)[0] == 255);   // outside the item's left edge: the ring
    CHECK(at(4, 14)[3] == 0 && at(24, 14)[3] == 0);      // the item's own area (its first column, its middle): clear
    CHECK(at(47, 0)[3] == 255);                          // square corner of the ring
    r.roundness = 100;                                   // a pill: the ring's corners are rounded too
    px = render(r, 40, 20, w, h);
    CHECK(at(0, 0)[3] == 0 && at(24, 1)[3] == 255);
    r.glow = 10;
    r.glowOpacity = 100;
    r.offsetY = 5;
    px = render(r, 40, 20, w, h);
    CHECK(margin(r) == 19 && w == 78 && h == 58);
    CHECK(at(39, 29)[3] == 0);                           // the item's area stays clear even with a glow under it
    CHECK(at(39, 19 + 20 + 4 + 3)[3] > at(39, 19 - 4 - 3)[3]);   // the shadow falls more below (offset down) than above
    CHECK(at(0, 0)[3] == 0);                             // far corner: nothing
    r.on = false;
    CHECK(margin(r) == 0);
    px = render(r, 40, 20, w, h);                        // a PNG of a border that's off is drawn as if on
    CHECK(w == 78);

    // Presets: the circle wants a square item; all are on.
    bool circle = false;
    for (auto& p : presets()) {
        CHECK(p.style.on);
        if (p.square) circle = p.style.roundness == 100;
    }
    CHECK(circle);
}

// A stand-in plugin for the chain: halves the sound; only "half.dll" is "switched on".
struct HalfExternal : ncap::dsp::External {
    float g;
    explicit HalfExternal(float g) : g(g) {}
    void process(float* x, std::size_t n) override {
        for (std::size_t i = 0; i < n * 2; ++i) x[i] *= g;
    }
    int latency() const override { return 7; }
};
static std::unique_ptr<ncap::dsp::External> halfFactory(const std::string& plugin, const std::map<std::string, float>& v) {
    if (plugin != "half.dll") return nullptr;
    auto it = v.find("gain");
    return std::make_unique<HalfExternal>(it == v.end() ? 0.5f : it->second);
}

static void testPlugins() {
    std::printf("plugins\n");
    using namespace ncap::plugins;
    // File names.
    CHECK(validFileName("tremolo.dll") && validFileName("My Effect 2.DLL"));
    CHECK(!validFileName("..\\evil.dll") && !validFileName("a/b.dll") && !validFileName("c:x.dll") && !validFileName("x.exe"));
    CHECK(!validFileName("con.dll") && !validFileName("NUL.dll") && !validFileName(".dll") && !validFileName(""));
    CHECK(!validFileName(std::string(130, 'a') + ".dll"));
    const std::uint8_t b[] = {0x00, 0x7f, 0xab, 0xff};
    CHECK(hex(b, 4) == "007fabff");

    // Nothing is on until enabled; enabling ties it to the hash; a changed file turns it off.
    const std::string h1(64, 'a'), h2(64, 'b');
    Registry r;
    CHECK(reconcile(r, {{"tremolo.dll", h1, 100}}).empty());
    CHECK(!r.find("tremolo.dll"));
    enable(r, {"tremolo.dll", h1, 100});
    CHECK(r.find("tremolo.dll")->enabled);
    CHECK(reconcile(r, {{"tremolo.dll", h1, 100}}).empty() && r.find("tremolo.dll")->enabled);
    auto msgs = reconcile(r, {{"TREMOLO.dll", h2, 100}});
    CHECK(msgs.size() == 1 && !r.find("tremolo.dll")->enabled && r.find("tremolo.dll")->offReason.find("changed") != std::string::npos);
    enable(r, {"tremolo.dll", h2, 100});
    CHECK(r.find("tremolo.dll")->enabled && r.find("tremolo.dll")->offReason.empty());
    msgs = reconcile(r, {});
    CHECK(msgs.size() == 1 && !r.find("tremolo.dll")->enabled && r.find("tremolo.dll")->offReason.find("no longer") != std::string::npos);

    // Saved and read back; a bad hash can't stay enabled; bad names dropped.
    enable(r, {"tremolo.dll", h2, 100});
    enable(r, {"other.dll", h1, 5});
    disable(r, "other.dll");
    Registry r2 = fromJson(toJson(r));
    CHECK(r2.records.size() == 2 && r2.find("tremolo.dll")->enabled && r2.find("tremolo.dll")->sha256 == h2 && !r2.find("other.dll")->enabled);
    r2 = fromJson(R"({"plugins":[{"file":"x.dll","sha256":"zz","enabled":true},{"file":"..\\y.dll","sha256":")" + h1 +
                  R"(","enabled":true},{"file":"x.dll","sha256":")" + h1 + R"(","enabled":true}]})");
    CHECK(r2.records.size() == 1 && !r2.records[0].enabled);
    CHECK(fromJson("not json").records.empty());

    // After a crash, the plugins that were running are switched off.
    enable(r, {"other.dll", h1, 5});
    const auto running = runningFromText(runningToText({"tremolo.dll", "..\\bad.dll"}) + "other.dll\r\n");
    CHECK(running.size() == 2);
    msgs = disableAfterCrash(r, running);
    CHECK(msgs.size() == 2 && !r.find("tremolo.dll")->enabled && !r.find("other.dll")->enabled);

    // A plugin's own description.
    Info i;
    i.api = 1;
    i.name = "Tremolo";
    i.hasCreate = i.hasDestroy = i.hasSetParam = i.hasProcess = true;
    i.params = {{"rate", "Rate", "Hz", 0.5f, 20, 5}, {"depth", "Depth", "%", 0, 100, 50}};
    std::string why;
    CHECK(validate(i, why));
    Info bad = i;
    bad.api = 2;
    CHECK(!validate(bad, why) && why.find("version 2") != std::string::npos);
    bad = i;
    bad.hasProcess = false;
    CHECK(!validate(bad, why));
    bad = i;
    bad.params[1].key = "rate";
    CHECK(!validate(bad, why));
    bad = i;
    bad.params[0].def = 30;
    CHECK(!validate(bad, why));
    bad = i;
    bad.params[0].max = NAN;
    CHECK(!validate(bad, why));
    bad = i;
    bad.params.resize(17, {"k", "K", "", 0, 1, 0});
    CHECK(!validate(bad, why));

    // In a chain: a plugin filter runs through the host's factory; one that isn't on passes sound through.
    using namespace ncap::dsp;
    Filter pf = Filter::make(Type::Plugin);
    pf.plugin = "half.dll";
    pf.values["gain"] = 0.25f;
    Filter off = pf;
    off.plugin = "missing.dll";
    const Chain chain = ncap::dsp::fromJson(ncap::dsp::toJson(Chain{pf, off}));
    CHECK(chain.size() == 2 && chain[0].type == Type::Plugin && chain[0].plugin == "half.dll" && chain[0].get("gain") == 0.25f);
    CHECK(ncap::dsp::fromJson(R"([{"type":"plugin","plugin":"..\\x.dll"},{"type":"plugin"}])").empty());
    {
        Processor none(chain);   // no host yet: neither runs
        CHECK(none.notRunning().size() == 2);
    }
    setExternalFactory(halfFactory);
    Processor p(chain);
    CHECK(p.notRunning().size() == 1 && p.notRunning()[0] == "missing.dll" && p.latencyFrames() == 7);
    float x[4] = {1, -1, 0.5f, 0.5f};
    p.process(x, 2);
    CHECK(x[0] == 0.25f && x[1] == -0.25f && x[2] == 0.125f);
    setExternalFactory(nullptr);
}


static void testDesign() {
    std::printf("designs\n");
    using namespace ncap::design;
    // Gradients: the ends, a middle stop, between stops.
    Fill g = Fill::linear({{0, {0, 0, 0, 255}}, {0.5f, {255, 0, 0, 255}}, {1, {255, 255, 255, 255}}}, 0);
    CHECK(colourAt(g, 0).r == 0 && colourAt(g, 0.5f).r == 255 && colourAt(g, 0.5f).g == 0 && colourAt(g, 1).g == 255);
    CHECK(colourAt(g, 0.25f).r == 128 || colourAt(g, 0.25f).r == 127);
    CHECK(colourAt(Fill::none(), 0.5f).a == 0 && colourAt(Fill::solid({1, 2, 3, 4}), 0.9f).b == 3);

    // Editing: ids, order, duplicate just above, layers.
    Document d;
    Element r;
    r.kind = Kind::Rect;
    r.x = 100, r.y = 100, r.w = 200, r.h = 100;
    const std::string a = add(d, r);
    Element t;
    t.kind = Kind::Text;
    t.text = "Hello";
    t.x = 500, t.y = 500, t.w = 300, t.h = 80;
    const std::string b = add(d, t);
    CHECK(a == "e1" && b == "e2" && d.elements.size() == 2 && d.find(a)->name == "Rectangle");
    const std::string c = duplicate(d, a);
    CHECK(c == "e3" && d.indexOf(c) == 1 && d.find(c)->x == 120 && d.find(c)->name == "Rectangle copy");
    CHECK(toTop(d, a) && d.indexOf(a) == 2 && toBottom(d, a) && d.indexOf(a) == 0 && !toBottom(d, a));
    CHECK(move(d, a, 1) && d.indexOf(a) == 1 && !move(d, b, 5));
    CHECK(remove(d, c) && !d.find(c) && !remove(d, "nope"));

    // Hit-testing: topmost first, rotation honoured, hidden and locked skipped, ellipses round.
    CHECK(hitTest(d, 150, 150) == a && hitTest(d, 600, 520) == b && hitTest(d, 50, 50).empty());
    d.find(b)->locked = true;
    CHECK(hitTest(d, 600, 520).empty());
    d.find(b)->locked = false;
    Element rot = r;
    rot.x = 1000, rot.y = 100, rot.w = 400, rot.h = 40, rot.rotation = 90;   // standing up: 40 wide, 400 tall about (1200, 120)
    const std::string rid = add(d, rot);
    CHECK(hitTest(d, 1200, 290) == rid && hitTest(d, 1390, 120).empty());
    Element el = r;
    el.kind = Kind::Ellipse;
    el.x = 0, el.y = 600, el.w = 200, el.h = 200;
    const std::string eid = add(d, el);
    CHECK(hitTest(d, 100, 700) == eid && hitTest(d, 5, 605).empty());   // the corner of its box is outside the circle

    // JSON: the same document back; nonsense dropped and clamped.
    d.background = g;
    d.find(b)->shadow = {true, 3, 4, 10, {0, 0, 0, 100}};
    d.find(b)->anim = Anim::SlideUp;
    d.find(b)->bold = true;
    const Document back = fromJson(toJson(d));
    CHECK(back.elements.size() == d.elements.size() && back.background == d.background && back.find(b)->shadow == d.find(b)->shadow);
    CHECK(back.find(b)->anim == Anim::SlideUp && back.find(b)->bold && back.find(b)->text == "Hello" && back.find(rid)->rotation == 90);
    CHECK(back.elements == d.elements);
    Element e4;
    e4.kind = Kind::Rect;
    CHECK(add(*const_cast<Document*>(&back), e4) == "e" + std::to_string(d.nextId));   // ids keep counting
    const Document bad = fromJson(R"({"width":99999,"height":-5,"elements":[{"kind":"blob","id":"x"},{"kind":"rect","id":"e9","opacity":7,"w":-3},{"kind":"rect","id":"e9"},{"kind":"text"}],"background":{"type":"linear","stops":[{"at":0,"colour":"#000"}]}})");
    CHECK(bad.width == 8192 && bad.height == 16 && bad.elements.size() == 1 && bad.elements[0].opacity == 1 && bad.elements[0].w == 1);
    CHECK(bad.background.type == Fill::None && bad.nextId == 10);

    // Snapping: to the page centre, to another element's edge, only within the threshold.
    Document s;
    s.width = 1000, s.height = 500;
    Element o = r;
    o.x = 600, o.y = 50, o.w = 100, o.h = 100;
    add(s, o);
    Snapped sn = snap(s, "", {447, 300, 100, 50}, 6);
    CHECK(near(sn.box.x, 450) && sn.guidesX.size() == 1 && near(sn.guidesX[0], 500));   // centre at 497 → 500
    sn = snap(s, "", {200, 147, 100, 50}, 6);
    CHECK(near(sn.box.y, 150) && near(sn.guidesY[0], 150));   // top meets the other's bottom (150)
    sn = snap(s, "", {200, 300, 100, 50}, 6);
    CHECK(sn.guidesX.empty() && sn.guidesY.empty() && near(sn.box.x, 200));
    sn = snap(s, "", {400, 300, 197, 50}, 6, true);   // resizing: the right edge to 600
    CHECK(near(sn.box.w, 200) && near(sn.box.x, 400));

    // Entrances.
    Element an = r;
    an.anim = Anim::Fade;
    an.animMs = 400;
    CHECK(near(pose(an, 0, 1920, 1080).opacity, 0) && near(pose(an, 400, 1920, 1080).opacity, 1) && pose(an, 200, 1920, 1080).opacity > 0.5f);
    an.anim = Anim::SlideLeft;
    CHECK(pose(an, 0, 1920, 1080).dx <= -(an.x + an.w) + 0.01f && near(pose(an, 400, 1920, 1080).dx, 0));
    an.anim = Anim::Pop;
    float peak = 0;
    for (int ms = 0; ms <= 400; ms += 10) peak = std::max(peak, pose(an, (float)ms, 1920, 1080).scale);
    CHECK(peak > 1.05f && near(pose(an, 400, 1920, 1080).scale, 1));
    an.anim = Anim::Wipe;
    CHECK(near(pose(an, 0, 1920, 1080).reveal, 0) && near(pose(an, 1000, 1920, 1080).reveal, 1));
    Document ad;
    add(ad, an);
    CHECK(animating(ad, 100) && !animating(ad, 450));

    // Templates: all valid and round-trip; placeholders.
    CHECK(templates().size() >= 8);
    for (auto& tp : templates()) {
        CHECK(!tp.doc.elements.empty() || tp.doc.writing.on);   // a Writing card is built when drawn (0.20)
        CHECK(fromJson(toJson(tp.doc)).elements == tp.doc.elements && fromJson(toJson(tp.doc)).writing == tp.doc.writing);
        if (!(fromJson(toJson(tp.doc)).elements == tp.doc.elements)) {
            const auto back = fromJson(toJson(tp.doc));
            for (size_t i = 0; i < tp.doc.elements.size() && i < back.elements.size(); ++i)
                if (!(back.elements[i] == tp.doc.elements[i])) std::printf("  template %s element %s differs\n", tp.id, tp.doc.elements[i].name.c_str());
        }
    }
    CHECK(fillPlaceholders("{twitch} and {twitch} / {x}", {{"twitch", "twitch.tv/cj"}}) == "twitch.tv/cj and twitch.tv/cj / {x}");
    // Parts between dots whose details aren't set are dropped with their dots; the designer shows the tags.
    const std::vector<std::pair<std::string, std::string>> vals = {{"twitch", "nightowl"}, {"youtube", ""}, {"instagram", "@owl"}};
    CHECK(fillPlaceholders("{twitch}   \u00b7   {youtube}   \u00b7   {instagram}", vals) == "nightowl   \u00b7   @owl");
    CHECK(fillPlaceholders("{youtube} \u00b7 {youtube}", vals).empty());
    CHECK(fillPlaceholders("{twitch} \u00b7 {youtube}", vals, true) == "nightowl   \u00b7   {youtube}");
    CHECK(fillPlaceholders("Line one\nTwitch: {twitch}", vals) == "Line one\nTwitch: nightowl");
    // Radial fills.
    const Fill rad = Fill::radial({{0, {255, 255, 255, 200}}, {1, {255, 255, 255, 0}}});
    CHECK(colourAt(rad, 0).a == 200 && colourAt(rad, 1).a == 0 && fromJson(toJson([&] { Document x; x.background = rad; return x; }())).background == rad);
}


static void testTrackNames() {
    std::printf("track names\n");
    using ncap::sourceutil::trackFromFileName;
    using T = ncap::sourceutil::TrackInfo;
    CHECK(trackFromFileName("C:\\Music\\Aurora Band - Night Sky.mp3") == (T{"Night Sky", "Aurora Band"}));
    CHECK(trackFromFileName("03 - Calm Waters.flac") == (T{"Calm Waters", ""}));
    CHECK(trackFromFileName("03. Lofi Girl - Snowfall.m4a") == (T{"Snowfall", "Lofi Girl"}));
    CHECK(trackFromFileName("/home/x/Quiet_Reading_Loop.wav") == (T{"Quiet Reading Loop", ""}));
    CHECK(trackFromFileName("1999 Song.mp3") == (T{"1999 Song", ""}));
    CHECK(trackFromFileName("Plain") == (T{"Plain", ""}));
    CHECK(trackFromFileName("Artist - .mp3") == (T{"Artist", ""}));
    // Designs that show only while music plays.
    namespace dz = ncap::design;
    const dz::Template* np = nullptr;
    for (auto& tp : dz::templates())
        if (std::string(tp.id) == "now-playing") np = &tp;
    CHECK(np && np->doc.onlyWhilePlaying && dz::usesBrand(np->doc));
    CHECK(np && dz::fromJson(dz::toJson(np->doc)).onlyWhilePlaying && !dz::fromJson(dz::toJson(dz::Document{})).onlyWhilePlaying);
    CHECK(dz::fillPlaceholders("{song} \u00B7 {artist}", {{"song", "Snowfall"}, {"artist", ""}}) == "Snowfall");
}


// A minimal GIF decoder for the test: the global palette, each frame's delay, transparency and pixels.
namespace {
struct GifOut {
    int w = 0, h = 0, frames = 0, loop = -1;
    std::vector<int> delays;
    std::vector<std::vector<int>> idx;
    std::vector<std::array<int, 3>> pal;
    int clear = -1;
};
bool gifDecode(const std::vector<std::uint8_t>& g, GifOut& o) {
    if (g.size() < 13 || std::memcmp(g.data(), "GIF89a", 6) != 0) return false;
    std::size_t p = 6;
    auto u16 = [&](std::size_t at) { return g[at] | (g[at + 1] << 8); };
    o.w = u16(p), o.h = u16(p + 2);
    const int flags = g[p + 4];
    p += 7;
    const int n = 1 << ((flags & 7) + 1);
    for (int i = 0; i < n; ++i, p += 3) o.pal.push_back({g[p], g[p + 1], g[p + 2]});
    int delay = 0;
    while (p < g.size()) {
        const int b = g[p++];
        if (b == 0x3B) return true;
        if (b == 0x21) {
            const int label = g[p++];
            if (label == 0xF9) {
                delay = u16(p + 2);
                if (g[p + 1] & 1) o.clear = g[p + 4];
            } else if (label == 0xFF && std::memcmp(&g[p + 1], "NETSCAPE2.0", 11) == 0) o.loop = u16(p + 14);
            while (g[p]) p += g[p] + 1;
            ++p;
            continue;
        }
        if (b != 0x2C) return false;
        const int fw = u16(p + 4), fh = u16(p + 6);
        p += 9;
        const int minCode = g[p++];
        std::vector<std::uint8_t> data;
        while (g[p]) {
            data.insert(data.end(), g.begin() + (long)p + 1, g.begin() + (long)p + 1 + g[p]);
            p += g[p] + 1;
        }
        ++p;
        // LZW
        std::vector<std::vector<int>> dict;
        const int clearCode = 1 << minCode, end = clearCode + 1;
        int size = minCode + 1;
        auto resetDict = [&] {
            dict.clear();
            for (int i = 0; i < clearCode + 2; ++i) dict.push_back({i});
            size = minCode + 1;
        };
        resetDict();
        std::vector<int> out, prev;
        std::size_t bit = 0;
        for (;;) {
            if (bit + size > data.size() * 8) break;
            int code = 0;
            for (int i = 0; i < size; ++i, ++bit) code |= ((data[bit / 8] >> (bit % 8)) & 1) << i;
            if (code == clearCode) {
                resetDict();
                prev.clear();
                continue;
            }
            if (code == end) break;
            std::vector<int> entry;
            if (code < (int)dict.size()) entry = dict[(size_t)code];
            else if (code == (int)dict.size() && !prev.empty()) entry = prev, entry.push_back(prev[0]);
            else return false;
            out.insert(out.end(), entry.begin(), entry.end());
            if (!prev.empty() && dict.size() < 4096) {
                auto ne = prev;
                ne.push_back(entry[0]);
                dict.push_back(ne);
                if ((int)dict.size() == (1 << size) && size < 12) ++size;
            }
            prev = entry;
        }
        if ((int)out.size() != fw * fh) return false;
        o.idx.push_back(out);
        o.delays.push_back(delay);
        ++o.frames;
    }
    return false;
}
}  // namespace

static void testGif() {
    std::printf("animated GIFs\n");
    const int w = 37, h = 23;   // odd sizes
    std::vector<gif::Frame> frames;
    for (int f = 0; f < 5; ++f) {
        gif::Frame fr;
        fr.bgra.resize((size_t)w * h * 4);
        fr.delayMs = 40;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                std::uint8_t* px = &fr.bgra[((size_t)y * w + x) * 4];
                // Four flat colours (exactly representable) and a see-through stripe that moves.
                const int q = (x < w / 2 ? 0 : 1) + (y < h / 2 ? 0 : 2);
                const std::uint8_t cols[4][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {240, 240, 240}};
                px[2] = cols[q][0], px[1] = cols[q][1], px[0] = cols[q][2];
                px[3] = (x == f * 3) ? 0 : 255;
            }
        frames.push_back(fr);
    }
    frames.push_back(frames.back());   // repeats merge into one longer frame
    frames.back().delayMs = 1000;
    const auto g = gif::encode(w, h, frames, false);
    GifOut o;
    CHECK(gifDecode(g, o));
    CHECK(o.w == w && o.h == h);
    CHECK(o.frames == 5);
    CHECK(o.loop == 0);
    CHECK(o.delays.size() == 5 && o.delays[0] == 4 && o.delays[4] == 104);
    CHECK(o.clear >= 0);
    bool exact = true, seeThrough = true;
    for (int f = 0; f < o.frames && f < 5; ++f)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const int i = o.idx[(size_t)f][(size_t)(y * w + x)];
                const std::uint8_t* px = &frames[(size_t)f].bgra[((size_t)y * w + x) * 4];
                if (px[3] == 0) {
                    seeThrough &= i == o.clear;
                    continue;
                }
                auto c = o.pal[(size_t)i];
                exact &= c[0] == px[2] && c[1] == px[1] && c[2] == px[0];
            }
    CHECK(exact);
    CHECK(seeThrough);
    // Many colours (more than 256, and long enough for the LZW table to fill and restart).
    gif::Frame big;
    const int bw = 300, bh = 200;
    big.bgra.resize((size_t)bw * bh * 4);
    std::uint32_t seed = 7;
    for (std::size_t i = 0; i < (size_t)bw * bh; ++i) {
        seed = seed * 1664525u + 1013904223u;
        big.bgra[i * 4] = (std::uint8_t)(seed >> 24), big.bgra[i * 4 + 1] = (std::uint8_t)(seed >> 16), big.bgra[i * 4 + 2] = (std::uint8_t)(seed >> 8);
        big.bgra[i * 4 + 3] = 255;
    }
    GifOut ob;
    CHECK(gifDecode(gif::encode(bw, bh, {big}), ob) && ob.frames == 1 && ob.loop == -1 && ob.clear == -1);
    CHECK(ob.pal.size() == 256);
    CHECK(gif::encode(0, 5, {big}).empty() && gif::encode(bw, bh, {}).empty());
    gif::Frame wrong;
    wrong.bgra.resize(10);
    CHECK(gif::encode(bw, bh, {wrong}).empty());
    // How long a design's entrance takes.
    design::Document d;
    CHECK(design::entranceMs(d) == 0);
    design::Element e;
    e.anim = design::Anim::Fade;
    e.animMs = 700;
    d.elements.push_back(e);
    e.animMs = 1200;
    e.visible = false;
    d.elements.push_back(e);
    CHECK(design::entranceMs(d) == 700);
}


static void testChecklist() {
    std::printf("pre-live checklist\n");
    namespace cl = ncap::checklist;
    CHECK(cl::defaultItems().size() == 4);
    const auto t = cl::tidy({"  Phone on silent ", "", "   ", "Phone on silent", "Water", std::string(100, 'x'), std::string(79, 'y') + "\xC3\xA9z"});
    CHECK(t.size() == 4 && t[0] == "Phone on silent" && t[1] == "Water");
    CHECK(t[2].size() == cl::kMaxChars);
    CHECK(t[3] == std::string(79, 'y'));   // not cut inside the é
    std::vector<std::string> many;
    for (int i = 0; i < 20; ++i) many.push_back("item " + std::to_string(i));
    CHECK(cl::tidy(many).size() == cl::kMaxItems);
    auto has = [](const std::vector<cl::Check>& c, cl::State st, const std::string& part) {
        for (auto& x : c)
            if (x.state == st && x.text.find(part) != std::string::npos) return true;
        return false;
    };
    // All good.
    cl::Snapshot s;
    s.destinations = {{"Twitch", true, 0}, {"YouTube", true, 0}};
    s.scene = "Starting Soon";
    s.mics = {{"Shure MV7", false, 1, 2.0, true}};
    auto c = cl::run(s);
    CHECK(has(c, cl::State::Ok, "Going live on Twitch and YouTube."));
    CHECK(has(c, cl::State::Ok, "Viewers will see Starting Soon first"));
    CHECK(has(c, cl::State::Ok, "Shure MV7 is picking you up"));
    CHECK(!cl::anyProblem(c));
    // The mic: quiet, never heard, muted, not routed, not working, none.
    s.mics[0].silentFor = 30;
    CHECK(has(cl::run(s), cl::State::Waiting, "Say something to check Shure MV7"));
    CHECK(!cl::anyProblem(cl::run(s)));   // waiting isn't a problem
    s.mics[0].silentFor = -1;
    CHECK(has(cl::run(s), cl::State::Waiting, "Say something"));
    s.mics[0].muted = true;
    CHECK(has(cl::run(s), cl::State::Warn, "is muted") && cl::anyProblem(cl::run(s)));
    s.mics[0].muted = false;
    s.mics[0].buses = 1u << 3;   // only Track 3
    CHECK(has(cl::run(s), cl::State::Warn, "isn't in the sound your stream carries"));
    s.destinations[1].bus = 3;   // YouTube carries Track 3
    CHECK(!has(cl::run(s), cl::State::Warn, "isn't in the sound"));
    s.mics[0].working = false;
    CHECK(has(cl::run(s), cl::State::Problem, "isn't working"));
    s.mics.clear();
    CHECK(has(cl::run(s), cl::State::Warn, "no microphone"));
    // Destinations: a missing key, none at all.
    s.destinations = {{"Twitch", true, 0}, {"Kick", false, 0}};
    c = cl::run(s);
    CHECK(has(c, cl::State::Ok, "Going live on Twitch.") && has(c, cl::State::Problem, "Kick has no stream key, so it won't start"));
    s.destinations = {{"Kick", false, 0}, {"Custom", false, 0}};
    CHECK(has(cl::run(s), cl::State::Problem, "Kick and Custom have no stream key, so they won't start"));
    cl::Destination kick{"Kick", false, 0};
    kick.hasServer = false;
    s.destinations = {{"Twitch", true, 0}, kick};
    c = cl::run(s);
    CHECK(has(c, cl::State::Problem, "Kick has no server address yet") && !has(c, cl::State::Problem, "stream key"));
    s.destinations.clear();
    CHECK(has(cl::run(s), cl::State::Problem, "No destination is switched on"));
    // The scene and the encoder.
    s.sceneEmpty = true;
    CHECK(has(cl::run(s), cl::State::Warn, "Starting Soon, is empty"));
    s.encodersKnown = false;
    CHECK(has(cl::run(s), cl::State::Waiting, "Checking this PC's video encoders"));
    s.encodersKnown = true;
    s.hardwareEncoder = false;
    CHECK(has(cl::run(s), cl::State::Warn, "No hardware video encoder"));
    s.recording = true;
    CHECK(has(cl::run(s), cl::State::Ok, "Recording is already on"));
}


static void testAutomation() {
    std::printf("automation\n");
    namespace au = ncap::automation;
    CHECK(au::normaliseExe("C:\\Program Files\\Krita\\bin\\Krita.EXE") == "krita.exe");
    CHECK(au::normaliseExe(" krita ") == "krita.exe");
    CHECK(au::normaliseExe("\"WritingStudio.exe\"") == "writingstudio.exe");
    CHECK(au::normaliseExe("/usr/bin/") == "" && au::normaliseExe("   ") == "" && au::normaliseExe(".exe") == "");
    au::Rule krita{"krita.exe", "Krita", au::When::Opens, "Art"};
    au::Rule game{"eldenring.exe", "", au::When::Closes, "Just chatting"};
    CHECK(au::describe(krita) == "When Krita opens, switch to Art");
    game.onlyLive = true;
    CHECK(au::describe(game) == "When eldenring.exe closes, switch to Just chatting, while live or recording");
    // JSON round trip, and bad entries skipped.
    const std::vector<au::Rule> rules = {krita, game};
    CHECK(au::fromJson(au::toJson(rules)) == rules);
    const auto bad = au::fromJson(R"([{"exe":"","when":"opens","scene":"A"},{"exe":"a","when":"later","scene":"A"},{"exe":"a","when":"opens"},5,
                                       {"exe":"Paint.exe","when":"closes","scene":"B","on":false}])");
    CHECK(bad.size() == 1 && bad[0].exe == "paint.exe" && bad[0].when == au::When::Closes && !bad[0].on);
    CHECK(au::fromJson("not json").empty() && au::fromJson("{}").empty());
    std::string many = "[";
    for (int i = 0; i < 30; ++i) many += std::string(i ? "," : "") + R"({"exe":"a.exe","when":"opens","scene":"S"})";
    CHECK(au::fromJson(many + "]").size() == au::kMaxRules);
    // The watcher: nothing on the first look, then changes only.
    au::Watcher w;
    std::vector<au::Rule> rs = {krita, game};
    rs[1].onlyLive = false;
    CHECK(w.update({"explorer.exe", "krita.exe", "eldenring.exe"}, rs, false) == -1);   // already open at start
    CHECK(w.update({"explorer.exe", "krita.exe", "eldenring.exe"}, rs, false) == -1);   // nothing changed
    CHECK(w.update({"explorer.exe", "krita.exe"}, rs, false) == 1);                     // the game closed
    CHECK(w.update({"explorer.exe"}, rs, false) == -1);                                 // Krita closing has no rule
    CHECK(w.update({"explorer.exe", "krita.exe"}, rs, false) == 0);                     // Krita opened
    CHECK(w.update({"explorer.exe", "krita.exe"}, rs, false) == -1);                    // still open: once only
    // Both at once: the last in the list wins.
    CHECK(w.update({"eldenring.exe"}, rs, false) == -1);   // Krita closed, the game opened: no rule for either
    CHECK(w.update({"krita.exe"}, rs, false) == 1);        // the game closed and Krita opened together
    // Off, and only while live.
    rs[0].on = false;
    w.update({}, rs, false);
    CHECK(w.update({"krita.exe"}, rs, false) == -1);
    rs[0].on = true;
    rs[0].onlyLive = true;
    w.update({}, rs, false);
    CHECK(w.update({"krita.exe"}, rs, false) == -1);
    w.update({}, rs, true);
    CHECK(w.update({"krita.exe"}, rs, true) == 0);
    w.reset();
    CHECK(w.update({}, rs, true) == -1);   // after a reset, the first look only notes what's running
}

static void testHotkeys() {
    std::printf("hotkeys\n");
    namespace hk = ncap::hotkeys;
    using hk::Combo;
    std::string why;
    CHECK(hk::text({hk::Ctrl | hk::Shift, 0x74}) == "Ctrl+Shift+F5");
    CHECK(hk::text({hk::Alt, 'G'}) == "Alt+G" && hk::text({0, 0x67}) == "Num 7" && hk::text({0, 0x21}) == "Page Up");
    CHECK(hk::allowed({0, 0x74}, why));                       // F5 alone
    CHECK(hk::allowed({hk::Shift, 0x80}, why));               // Shift+F17
    CHECK(hk::allowed({0, 0x61}, why));                       // Num 1 alone
    CHECK(hk::allowed({hk::Ctrl, 'G'}, why) && hk::allowed({hk::Ctrl | hk::Alt, '1'}, why));
    CHECK(!hk::allowed({0, 'G'}, why) && why.find("need Ctrl, Alt or Win") != std::string::npos);
    CHECK(!hk::allowed({hk::Shift, 'G'}, why));               // Shift+G is a capital G
    CHECK(!hk::allowed({0, 0x20}, why) && !hk::allowed({hk::Shift, 0x28}, why));   // Space, Shift+Down
    CHECK(!hk::allowed({hk::Ctrl, 0x11}, why) && why == "Add a key to go with it.");
    CHECK(!hk::allowed({0, 0x2C}, why) && why == "Print Screen belongs to Windows.");
    CHECK(!hk::allowed({hk::Win, 'D'}, why));
    CHECK(!hk::allowed({hk::Ctrl | hk::Alt, 0x2E}, why) && !hk::allowed({hk::Alt, 0x09}, why) && !hk::allowed({hk::Alt, 0x73}, why));
    CHECK(!hk::allowed({0x10, 0x74}, why));                   // MOD_NOREPEAT and other bits
    CHECK(!hk::allowed({0, 0x14}, why));                      // Caps Lock
    CHECK(hk::describe(hk::Action::Scene, "Gameplay") == "Switch to Gameplay" && hk::describe(hk::Action::Marker, "") == "Add a marker to the recording");
    CHECK(hk::describe(hk::Action::ToggleSource, "Webcam") == "Show or hide Webcam" && hk::needsTarget(hk::Action::ToggleSource));
    CHECK(hk::actionKey(hk::Action::ToggleSource) == std::string("toggle-source"));
    for (int i = 0; i < hk::kActions; ++i) {
        hk::Action a;
        CHECK(hk::actionFromKey(hk::actionKey((hk::Action)i), a) && a == (hk::Action)i);
    }
    // JSON: a round trip; bad, unusable, repeated and target-less ones skipped; stray targets dropped.
    std::vector<hk::Binding> bs = {{{0, 0x74}, hk::Action::Scene, "Gameplay"}, {{hk::Ctrl, 'R'}, hk::Action::ToggleRecord, ""},
                                   {{hk::Ctrl | hk::Shift, 'M'}, hk::Action::ToggleMute, "Mic"}};
    CHECK(hk::fromJson(hk::toJson(bs)) == bs);
    const auto got = hk::fromJson(R"([{"mods":0,"vk":71,"action":"scene","target":"A"},
        {"mods":0,"vk":116,"action":"marker","target":"junk"},
        {"mods":0,"vk":116,"action":"stop-sounds"},
        {"mods":2,"vk":77,"action":"toggle-mute"},
        {"mods":2,"vk":78,"action":"dance"},
        {"mods":-1,"vk":78,"action":"marker"}, 7,
        {"mods":2,"vk":79,"action":"play-sound","target":"Applause"}])");
    CHECK(got.size() == 2);
    CHECK(got.size() == 2 && got[0].action == hk::Action::Marker && got[0].target.empty() && got[1].target == "Applause");
    CHECK(hk::fromJson("nope").empty());
}

static void testAuroraSky() {
    std::printf("aurora sky\n");
    namespace as = ncap::aurora_sky;
    as::Settings s;
    CHECK(as::fromJson(as::toJson(s)) == s);
    const auto bad = as::fromJson(R"({"speed":99,"brightness":-4,"colour1":"nope","night":"#102030","width":5,"stars":false})");
    CHECK(bad.speed == 3.0f && bad.brightness == 0.3f && bad.colour1 == s.colour1 && bad.night == (as::Rgba{16, 32, 48, 255}) && bad.width == 16 && !bad.stars);
    CHECK(as::fromJson("[]") == s);
    // Every value stays in range, over hours.
    bool inRange = true;
    for (float sec : {0.0f, 12.5f, 3600.0f, 36000.0f})
        for (int y = 0; y <= 20; ++y)
            for (int x = 0; x <= 20; ++x) {
                const auto c = as::sample(s, x / 20.0f, y / 20.0f, sec, 1920, 1080);
                inRange &= c.r >= 0 && c.r <= 1 && c.g >= 0 && c.g <= 1 && c.b >= 0 && c.b <= 1 && std::isfinite(c.r + c.g + c.b);
            }
    CHECK(inRange);
    // The aurora: brighter in the middle band than at the very top or bottom; it moves.
    auto lum = [&](float u, float v, float t) {
        const auto c = as::sample(s, u, v, t, 1920, 1080);
        return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b;
    };
    float mid = 0, top = 0, bottom = 0;
    for (int x = 0; x < 50; ++x) {
        const float u = x / 50.0f;
        mid += lum(u, 0.45f, 3), bottom += lum(u, 0.97f, 3), top += lum(u, 0.02f, 3);
    }
    CHECK(mid > bottom * 1.5f && mid > top);
    float change = 0;
    for (int x = 0; x < 50; ++x) change += std::fabs(lum(x / 50.0f, 0.45f, 0) - lum(x / 50.0f, 0.45f, 8));
    CHECK(change > 0.5f);
    // Brightness scales the light, not the sky; the night colour shows where there's no aurora.
    as::Settings dim = s;
    dim.brightness = 0.3f;
    CHECK(lum(0.5f, 0.45f, 3) > as::sample(dim, 0.5f, 0.45f, 3, 1920, 1080).g * 0.7152f);
    as::Settings red = s;
    red.night = {200, 0, 0, 255};
    red.stars = false;
    const auto low = as::sample(red, 0.5f, 0.99f, 0, 1920, 1080);
    CHECK(low.r > 0.7f && low.r > low.b);
    // Speed: twice as fast at t is the same as normal at 2t.
    as::Settings fast = s;
    fast.speed = 2;
    fast.stars = s.stars = false;
    const auto a = as::sample(fast, 0.3f, 0.5f, 5, 1920, 1080), b = as::sample(s, 0.3f, 0.5f, 10, 1920, 1080);
    CHECK(std::fabs(a.r - b.r) < 1e-4f && std::fabs(a.g - b.g) < 1e-4f);
    // Stars: a few, only in the upper sky, none when switched off.
    s.stars = true;
    as::Settings plain = s;
    plain.stars = false;
    int starsUp = 0, starsDown = 0;
    for (int y = 0; y < 540; y += 2)
        for (int x = 0; x < 1920; x += 2) {
            const float u = (x + 1) / 1920.0f, v = (y + 1) / 1080.0f;
            const float d = as::sample(s, u, v, 1, 1920, 1080).r - as::sample(plain, u, v, 1, 1920, 1080).r;
            if (d > 0.05f) (v < 0.35f ? starsUp : starsDown)++;
        }
    CHECK(starsUp > 20 && starsUp < 2000);
    CHECK(starsDown < starsUp);
    // The shader carries the colours, speed and brightness.
    const std::string hl = as::shader(s);
    CHECK(hl.find("float4 ps(V_ i) : SV_Target") != std::string::npos && hl.find("0.2471, 0.8118, 0.5569") != std::string::npos);
    CHECK(hl.find("flags_.w * 1.0000") != std::string::npos && hl.find("if (1)") != std::string::npos);
}

static void testFollow() {
    std::printf("items following items\n");
    SceneCollection c;
    const Id sc = c.current();
    const Id cam = c.addItem(sc, c.addSource(SourceKind::Camera, "Camera"), {100, 200, 400, 300});
    const Id frame = c.addItem(sc, c.addSource(SourceKind::Design, "Frame"), {90, 190, 420, 320});
    const Id tag = c.addItem(sc, c.addSource(SourceKind::Text, "Name"), {100, 500, 200, 40});
    const Id loose = c.addItem(sc, c.addSource(SourceKind::Image, "Logo"));   // no size set
    std::string err;
    CHECK(!c.followItem(sc, frame, frame, err));
    CHECK(!c.followItem(sc, frame, loose, err) && err.find("size") != std::string::npos);
    CHECK(c.followItem(sc, frame, cam, err));
    CHECK(c.followItem(sc, tag, frame, err));   // a chain: the name under the frame
    CHECK(!c.followItem(sc, cam, tag, err) && err == "That one already follows this one.");   // no circles
    auto near = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
    // Moving the camera moves the frame and, through it, the name.
    Transform t = c.item(sc, cam)->transform;
    t.x += 50, t.y -= 20;
    c.setTransform(sc, cam, t);
    const Transform* f = &c.item(sc, frame)->transform;
    CHECK(near(f->x, 140) && near(f->y, 170) && near(f->width, 420) && near(f->height, 320));
    CHECK(near(c.item(sc, tag)->transform.x, 150) && near(c.item(sc, tag)->transform.y, 480));
    // Resizing it to double: the frame doubles about it, keeping its margins in proportion.
    t = c.item(sc, cam)->transform;
    t.width = 800, t.height = 600;
    c.setTransform(sc, cam, t);
    f = &c.item(sc, frame)->transform;
    CHECK(near(f->x, 130) && near(f->y, 160) && near(f->width, 840) && near(f->height, 640));
    // Turning it: the frame turns with it, about the camera's centre.
    t = c.item(sc, cam)->transform;
    t.rotation = 90;
    c.setTransform(sc, cam, t);
    f = &c.item(sc, frame)->transform;
    const float ccx = t.x + t.width / 2, ccy = t.y + t.height / 2;
    CHECK(near(f->rotation, 90) && near(f->x + f->width / 2, ccx) && near(f->y + f->height / 2, ccy));   // centred on it, so still centred
    // An item moved itself while following keeps following from its new place.
    t.rotation = 0;
    c.setTransform(sc, cam, t);
    Transform ft = c.item(sc, frame)->transform;
    ft.x += 10;
    c.setTransform(sc, frame, ft);
    t = c.item(sc, cam)->transform;
    t.x += 100;
    c.setTransform(sc, cam, t);
    CHECK(near(c.item(sc, frame)->transform.x, ft.x + 100));
    // Saved and loaded; duplicated scenes follow their own copies.
    SceneCollection d;
    CHECK(d.fromJson(c.toJson()));
    CHECK(d.item(sc, frame)->follow == c.item(sc, frame)->follow);
    const Id dup = c.duplicateScene(sc);
    const Scene* ds = c.scene(dup);
    Id dupCam, dupFrame;
    for (auto& i : ds->items) {
        if (i.source == c.item(sc, cam)->source) dupCam = i.id;
        if (i.source == c.item(sc, frame)->source) dupFrame = i.id;
    }
    CHECK(c.item(dup, dupFrame)->follow.item == dupCam);
    t = c.item(dup, dupCam)->transform;
    t.y += 33;
    const float before = c.item(sc, frame)->transform.y;
    c.setTransform(dup, dupCam, t);
    CHECK(near(c.item(sc, frame)->transform.y, before));   // the original scene's frame didn't move
    // Removing the camera: the frame stays where it is and follows nothing.
    const Transform keep = c.item(sc, frame)->transform;
    CHECK(c.removeItem(sc, cam));
    CHECK(c.item(sc, frame)->follow.item.empty() && near(c.item(sc, frame)->transform.x, keep.x));
    CHECK(c.unfollow(sc, tag) && !c.unfollow(sc, tag));
    // A file whose item follows one that isn't there: loaded not following.
    std::string text = c.toJson();
    nlohmann::json j = nlohmann::json::parse(text);
    for (auto& s : j["scenes"])
        for (auto& i : s["items"]) i["follow"] = {{"item", "i999999"}, {"x", 0}, {"y", 0}, {"w", 1}, {"h", 1}};
    SceneCollection e;
    CHECK(e.fromJson(j.dump()) && e.item(sc, frame) && e.item(sc, frame)->follow.item.empty());
}

static void testBrandVideos() {
    std::printf("brand kit videos\n");
    design::Brand b = design::defaultBrand();
    CHECK(b.stinger.empty() && b.stingerCutMs == 500 && b.intro.empty() && b.outro.empty());
    b.stinger = "C:\\Users\\cj\\AppData\\Local\\NorthRay\\Brand\\Videos\\swoosh.webm";
    b.stingerCutMs = 1200;
    b.intro = "C:\\kit\\intro.mp4";
    b.outro = "C:\\kit\\outro.mp4";
    CHECK(design::brandFromJson(design::toJson(b)) == b);
    const auto bad = design::brandFromJson(R"({"stinger":5,"stingerCutMs":99999,"intro":"","outro":")" + std::string(2000, 'x') + "\"}");
    CHECK(bad.stinger.empty() && bad.stingerCutMs == 10000 && bad.intro.empty() && bad.outro.empty());
    CHECK(design::brandFromJson(R"({"stingerCutMs":-5})").stingerCutMs == 0);
}

static void testSceneTemplates() {
    std::printf("scene templates\n");
    namespace st = ncap::scene_templates;
    // 40 layouts with chat and 40 without (0.27), 5 to 7 of each for every kind of stream, each with a chat box exactly
    // when it says so, and every id different.
    CHECK(st::all().size() == 80);
    {
        int withChat = 0;
        std::set<std::string> ids;
        bool chatMatches = true, typesKnown = true;
        for (auto& t : st::all()) {
            withChat += t.chat;
            ids.insert(t.id);
            bool hasChat = false;
            for (auto& p : t.parts) hasChat |= p.kind == st::PartKind::Design && std::string(p.design) == "chat-box";
            chatMatches &= hasChat == t.chat;
            bool known = false;
            for (auto* ty : st::types()) known |= std::string(ty) == t.type;
            typesKnown &= known;
            if (hasChat != t.chat) std::printf("  %s: chat %d but has a chat box %d\n", t.id, (int)t.chat, (int)hasChat);
        }
        CHECK(withChat == 40 && ids.size() == 80 && chatMatches && typesKnown);
        for (auto* ty : st::types()) {
            int with = 0, without = 0;
            for (auto& t : st::all())
                if (std::string(t.type) == ty) (t.chat ? with : without)++;
            CHECK(with >= 5 && with <= 7 && without >= 5 && without <= 7);
        }
    }
    auto doc = [](const std::string& id) -> const design::Document* {
        for (auto& t : design::templates())
            if (id == t.id) return &t.doc;
        return nullptr;
    };
    CHECK(doc("writing") && doc("writing-bookish") && doc("show-title") && !doc("book-card") && !doc("cast-list"));
    {   // The Writing card's book part: its cover picture comes from {cover} (Writing Studio's book being written).
        design::Clock none;
        const design::Document built = design::buildWritingCard(*doc("writing"), {{"book", "Dragonfall"}}, none);
        bool coverPic = false;
        for (auto& e : built.elements) coverPic |= e.kind == design::Kind::Image && e.file == "{cover}";
        CHECK(coverPic);
        CHECK(design::fillPlaceholders("{cover}", {{"cover", "C:\\lib\\objects\\4b\\a7"}}) == "C:\\lib\\objects\\4b\\a7");
        CHECK(design::fillPlaceholders("{cover}", {{"cover", ""}}).empty());
    }
    const float cw = 1920, ch = 1080;
    for (auto& t : st::all()) {
        std::vector<st::Rect> placed;
        bool ok = true;
        for (std::size_t i = 0; i < t.parts.size(); ++i) {
            const st::Part& p = t.parts[i];
            const design::Document* d = p.kind == st::PartKind::Design ? doc(p.design) : nullptr;
            if (p.kind == st::PartKind::Design && !d) ok = false;
            st::Rect r;
            if (p.follows >= 0) {
                // Follows an earlier camera; a facecam frame's opening goes over it.
                ok &= p.follows < (int)i && t.parts[(size_t)p.follows].kind == st::PartKind::Camera && d;
                const design::Element* hole = d ? d->find(d->elements.empty() ? "" : d->elements[0].id) : nullptr;
                ok &= hole && hole->name == "Frame";
                r = hole ? st::frameAround(placed[(size_t)p.follows], (float)d->width, (float)d->height, {hole->x, hole->y, hole->w, hole->h}) : placed[0];
            } else {
                r = st::place(p, cw, ch, d ? (float)d->width : 0, d ? (float)d->height : 0);
            }
            // Everything on the canvas (a pixel or two of slack).
            ok &= r.x >= -2 && r.y >= -2 && r.x + r.w <= cw + 2 && r.y + r.h <= ch + 2 && r.w > 50 && r.h > 20;
            if (!ok) std::printf("  %s part %zu: %.0f,%.0f %.0fx%.0f\n", t.id, i, r.x, r.y, r.w, r.h);
            placed.push_back(r);
        }
        CHECK(ok);
    }
    // Every layout has what's playing (0.27), once, shown only while music plays, and nothing on top of anything else:
    // what's playing and the chat cover nothing and nothing covers them (the screen, a sky and a full-page
    // holding screen are backgrounds; what's playing also keeps clear of a holding screen's own words and pictures).
    for (auto& t : st::all()) {
        struct Box {
            st::Rect r;
            std::string what;
        };
        std::vector<Box> boxes;
        std::vector<st::Rect> placed;
        int playing = 0;
        for (std::size_t i = 0; i < t.parts.size(); ++i) {
            const st::Part& p = t.parts[i];
            const design::Document* d = p.kind == st::PartKind::Design ? doc(p.design) : nullptr;
            st::Rect r;
            if (p.follows >= 0 && d && !d->elements.empty()) {
                const auto& h = d->elements[0];
                r = st::frameAround(placed[(size_t)p.follows], (float)d->width, (float)d->height, {h.x, h.y, h.w, h.h});
                boxes[(size_t)p.follows].r = r;   // the camera's room is its frame's
                boxes.push_back({{0, 0, 0, 0}, ""});
                placed.push_back(r);
                continue;
            }
            r = st::place(p, cw, ch, d ? (float)d->width : 0, d ? (float)d->height : 0);
            placed.push_back(r);
            const bool background = p.kind == st::PartKind::Display || p.kind == st::PartKind::AuroraSky || p.kind == st::PartKind::AuroraPulse ||
                                    (p.kind == st::PartKind::Design && p.w >= 0.99f);
            if (d && std::string(p.design) == "now-playing") {
                ++playing;
                CHECK(d->onlyWhilePlaying);
            }
            if (background && d) {   // a holding screen's own words and pictures
                const float k = cw / (float)d->width;
                for (auto& e : d->elements)
                    if (e.visible && e.w * e.h < 0.5f * d->width * d->height && e.kind != design::Kind::Rect && e.kind != design::Kind::Ellipse)
                        boxes.push_back({{e.x * k, e.y * k, e.w * k, e.h * k}, std::string(p.design) + ":" + e.name});
            }
            boxes.push_back({background ? st::Rect{0, 0, 0, 0} : r, background ? "" : (d ? p.design : p.kind == st::PartKind::Camera ? "camera" : "?")});
        }
        if (playing != 1) std::printf("  %s: now playing %d times\n", t.id, playing);
        CHECK(playing == 1);
        bool clear = true;
        for (std::size_t a = 0; a < boxes.size(); ++a)
            for (std::size_t b = a + 1; b < boxes.size(); ++b) {
                const st::Rect &x = boxes[a].r, &y = boxes[b].r;
                if (x.w <= 0 || y.w <= 0) continue;
                // A holding screen's own words are checked against what's playing only (its chat sits beside them).
                const bool bgA = boxes[a].what.find(':') != std::string::npos, bgB = boxes[b].what.find(':') != std::string::npos;
                if ((bgA || bgB) && boxes[a].what != "now-playing" && boxes[b].what != "now-playing") continue;
                // A name, title or logo may sit over the camera's edge by design; what's playing and chat never cover anything.
                auto strict = [](const std::string& w) { return w == "now-playing" || w == "chat-box"; };
                if (!strict(boxes[a].what) && !strict(boxes[b].what)) continue;
                const float ox = std::min(x.x + x.w, y.x + y.w) - std::max(x.x, y.x), oy = std::min(x.y + x.h, y.y + y.h) - std::max(x.y, y.y);
                if (ox > 4 && oy > 4) {
                    clear = false;
                    std::printf("  %s: %s overlaps %s by %.0fx%.0f\n", t.id, boxes[a].what.c_str(), boxes[b].what.c_str(), ox, oy);
                }
            }
        CHECK(clear);
    }
    // Shapes kept: a design's page shape, the camera 16:9, the screen the canvas.
    const st::Rect cam = st::place({st::PartKind::Camera, "", 0.1f, 0.1f, 0.5f}, cw, ch);
    CHECK(std::fabs(cam.w / cam.h - 16.0f / 9) < 1e-3f && std::fabs(cam.x - 192) < 1e-3f);
    const st::Rect bc = st::place({st::PartKind::Design, "writing", 0, 0, 0.5f}, cw, ch, 900, 320);
    CHECK(std::fabs(bc.w / bc.h - 900.0f / 320) < 1e-3f);
    const st::Rect scr = st::place({st::PartKind::Display, "", 0, 0, 1}, 1280, 720);
    CHECK(scr.w == 1280 && scr.h == 720);
    // A frame's opening lands exactly on the camera.
    const st::Rect f = st::frameAround({100, 200, 640, 360}, 680, 420, {20, 20, 640, 360});
    CHECK(f.x == 80 && f.y == 180 && f.w == 680 && f.h == 420);
    const st::Rect f2 = st::frameAround({100, 200, 320, 180}, 680, 420, {20, 20, 640, 360});
    CHECK(f2.x == 90 && f2.y == 190 && f2.w == 340 && f2.h == 210);
}

// The free music collection's catalogue (0.25): safe file names, hashes, sizes and licences only; credits for CC BY.
static void testGenres() {
    std::printf("genres\n");
    namespace su = ncap::sourceutil;
    const std::vector<std::string> f = {"C:\\Lib\\Music\\NorthRay free music\\Lo-fi and chill\\a.mp3", "C:\\Lib\\Music\\NorthRay free music\\Classical\\b.mp3",
                                        "C:/x/Lo-fi and chill/c.mp3", "song.mp3", "D:\\Classical\\d.mp3"};
    CHECK(su::genreOf(f[0]) == "Lo-fi and chill" && su::genreOf(f[2]) == "Lo-fi and chill" && su::genreOf("song.mp3").empty() && su::genreOf("/a.mp3").empty());
    const auto g = su::genresIn(f);
    CHECK(g.size() == 2 && g[0] == "Lo-fi and chill" && g[1] == "Classical");
    const auto p = su::filesPlaying(f, {"Classical"});
    CHECK(p.size() == 3 && p[0] == f[0] && p[1] == f[2] && p[2] == f[3]);
    CHECK(su::filesPlaying(f, {}).size() == 5 && su::filesPlaying(f, {"Lo-fi and chill", "Classical"}).size() == 1);
    // Given genres win over folders (the free music: every file in the library's one folder).
    const std::vector<std::string> lib = {"C:\\Lib\\files\\1a.mp3", "C:\\Lib\\files\\2b.mp3", "C:\\Lib\\files\\3c.mp3"};
    const su::GenreMap moods = {{lib[0], "Calm and ambient"}, {lib[1], "Classical"}, {lib[2], "Calm and ambient"}};
    CHECK(su::genresIn(lib).size() == 1 && su::genresIn(lib, moods) == (std::vector<std::string>{"Calm and ambient", "Classical"}));
    CHECK(su::filesPlaying(lib, {"Calm and ambient"}, moods) == std::vector<std::string>{lib[1]});
}

static void testMusicCollection() {
    std::printf("music collection\n");
    namespace mu = ncap::music;
    const std::string h(64, 'a');
    auto one = [&](const std::string& file, const std::string& licence, const std::string& credit, std::uint64_t size = 1000, const std::string& sha = std::string(64, 'a')) {
        return std::string("{\"file\":\"") + file + "\",\"title\":\"T\",\"artist\":\"A\",\"mood\":\"Upbeat\",\"licence\":\"" + licence +
               "\",\"author\":\"Someone\",\"source\":\"S\",\"sourceUrl\":\"https://example.org\",\"credit\":\"" + credit + "\",\"size\":" +
               std::to_string(size) + ",\"sha256\":\"" + sha + "\",\"seconds\":120}";
    };
    auto cat = [&](const std::string& tracks) { return "{\"format\":\"northray-music\",\"version\":1,\"name\":\"Free\",\"tracks\":[" + tracks + "]}"; };
    mu::Collection c;
    std::string err;
    CHECK(mu::parse(cat(one("Holizna - First Snow.mp3", "CC0", "") + "," + one("Kevin MacLeod - Wallpaper.mp3", "CC BY 4.0", "Wallpaper Kevin MacLeod")), c, err));
    CHECK(c.tracks.size() == 2 && !c.tracks[0].needsCredit() && c.tracks[1].needsCredit());
    CHECK(mu::totalBytes(c) == 2000);
    CHECK(mu::libraryFolder(c.tracks[0]) == "Music/NorthRay free music/Upbeat");
    CHECK(mu::fileUrl(c.tracks[0], "https://x/music/") == "https://x/music/Holizna%20-%20First%20Snow.mp3");
    const std::string credits = mu::creditsText(c);
    CHECK(credits.find("Wallpaper Kevin MacLeod") != std::string::npos && credits.find("CC0") != std::string::npos);
    CHECK(credits.find("Wallpaper Kevin MacLeod") < credits.find("\"T\" by Someone"));   // CC BY first
    mu::Collection back;
    CHECK(mu::parse(mu::toJson(c), back, err) && back.tracks.size() == 2 && back.tracks[1].credit == "Wallpaper Kevin MacLeod");
    // Refused: paths, other files, bad hashes, sizes, licences, CC BY without its credit, repeats, not a catalogue.
    CHECK(!mu::parse(cat(one("..\\\\evil.mp3", "CC0", "")), c, err));
    CHECK(!mu::parse(cat(one("sub/evil.mp3", "CC0", "")), c, err));
    CHECK(!mu::parse(cat(one("run.exe", "CC0", "")), c, err));
    CHECK(!mu::parse(cat(one("a.mp3", "CC0", "", 1000, "XYZ")), c, err));
    CHECK(!mu::parse(cat(one("a.mp3", "CC0", "", 0)), c, err));
    CHECK(!mu::parse(cat(one("a.mp3", "CC0", "", 64ull * 1024 * 1024)), c, err));
    CHECK(!mu::parse(cat(one("a.mp3", "CC BY-NC 4.0", "x")), c, err) && err.find("licence") != std::string::npos);
    CHECK(!mu::parse(cat(one("a.mp3", "CC BY 4.0", "")), c, err));
    CHECK(!mu::parse(cat(one("a.mp3", "CC0", "") + "," + one("a.mp3", "CC0", "")), c, err));
    CHECK(!mu::parse("{\"format\":\"other\"}", c, err) && !mu::parse("nonsense", c, err));
    (void)h;
    // Where the tracks come from (0.28.1): the music branch, or the catalogue's own https base; anything else refused.
    CHECK(std::string(mu::kMusicBase).rfind("https://raw.githubusercontent.com/", 0) == 0 && mu::tracksBase(c).empty() == false);
    auto withBase = [&](const std::string& b) {
        return "{\"format\":\"northray-music\",\"version\":1,\"name\":\"Free\",\"base\":\"" + b + "\",\"tracks\":[" + one("a.mp3", "CC0", "") + "]}";
    };
    mu::Collection b;
    CHECK(mu::parse(withBase("https://cdn.example.org/m/"), b, err) && mu::tracksBase(b) == "https://cdn.example.org/m/");
    CHECK(mu::fileUrl(b.tracks[0], mu::tracksBase(b)) == "https://cdn.example.org/m/a.mp3");
    mu::Collection rt;
    CHECK(mu::parse(mu::toJson(b), rt, err) && rt.base == b.base);
    CHECK(!mu::parse(withBase("http://x/m/"), b, err) && !mu::parse(withBase("https://x/m"), b, err));
}

static void testVisualiser() {
    std::printf("sound visualiser\n");
    namespace vz = ncap::visualiser;
    // The FFT: a pure tone lands in its bin.
    std::vector<std::complex<float>> a(64);
    for (int i = 0; i < 64; ++i) a[(size_t)i] = {std::cos(2 * 3.14159265f * 5 * i / 64), 0};
    vz::fft(a);
    CHECK(std::abs(a[5]) > 31 && std::abs(a[5]) < 33 && std::abs(a[6]) < 1e-3f && std::abs(a[0]) < 1e-3f);
    auto feed = [](vz::Analyser& an, float hz, float amp, float seconds) {
        std::vector<float> s((size_t)(an.sampleRate() * seconds));
        for (std::size_t i = 0; i < s.size(); ++i) s[i] = amp * std::sin(2 * 3.14159265f * hz * (float)i / an.sampleRate());
        an.push(s.data(), s.size());
    };
    auto loudest = [](const vz::Analyser& an) {
        return (int)(std::max_element(an.bands().begin(), an.bands().end()) - an.bands().begin());
    };
    // Silence: nothing.
    vz::Analyser q;
    std::vector<float> zeros(48000, 0.0f);
    q.push(zeros.data(), zeros.size());
    CHECK(*std::max_element(q.bands().begin(), q.bands().end()) == 0 && q.level() == 0);
    // A low tone lights a low band, a high tone a high one; a loud one near full, a quiet one less.
    vz::Analyser lo, hi;
    feed(lo, 100, 0.5f, 0.5f);
    feed(hi, 5000, 0.5f, 0.5f);
    CHECK(lo.bands().size() == 32 && loudest(lo) < 8 && loudest(hi) > 20);
    CHECK(lo.bands()[(size_t)loudest(lo)] > 0.85f && lo.level() > 0.8f);
    vz::Analyser quiet;
    feed(quiet, 100, 0.01f, 0.5f);   // -40 dB
    CHECK(quiet.bands()[(size_t)loudest(quiet)] > 0.3f && quiet.bands()[(size_t)loudest(quiet)] < lo.bands()[(size_t)loudest(lo)] - 0.3f);
    // Falls away slowly after the sound stops: still there after 100 ms, nearly gone after 2 s.
    const float before = lo.bands()[(size_t)loudest(lo)];
    lo.push(zeros.data(), 4800);
    const float after100 = lo.bands()[(size_t)loudest(lo)];
    CHECK(after100 < before && after100 > before * 0.5f);
    lo.push(zeros.data(), zeros.size());
    lo.push(zeros.data(), zeros.size());
    CHECK(lo.bands()[2] < 0.05f && lo.level() < 0.05f);
    // Rises fast: within about 50 ms.
    vz::Analyser up;
    feed(up, 1000, 0.5f, 0.06f);
    CHECK(*std::max_element(up.bands().begin(), up.bands().end()) > 0.6f);
    // Bad samples are ignored; settings are kept in range.
    vz::Analyser bad(44100, {200, 1, 100000, -70, 30, 350});
    const float junk[4] = {NAN, INFINITY, 5.0f, -5.0f};
    bad.push(junk, 4);
    CHECK(bad.bands().size() == (size_t)vz::kMaxBands);
    bool finite = true;
    for (float v : bad.bands()) finite &= std::isfinite(v) && v >= 0 && v <= 1;
    CHECK(finite);
}


// Words Windows' shader compiler (fxc/D3DCompile) reserves, which other compilers (Wine's) may let through as
// names: a shader using one compiles here and fails on Windows (0.10.28's "float line" did). Comments are skipped.
static std::string hlslReservedWordIn(const std::string& src) {
    static const char* reserved[] = {"line", "lineadj", "point", "triangle", "triangleadj", "sample", "centroid", "linear",
                                     "nointerpolation", "noperspective", "precise", "shared", "groupshared", "snorm", "unorm",
                                     "row_major", "column_major", "packoffset", "technique", "technique10", "pass", "compile",
                                     "string", "texture", "sampler", "vector", "matrix", "inline", "uniform", "volatile",
                                     "extern", "export", "half", "double", "dword", "pixelfragment", "vertexfragment",
                                     "stateblock", "stateblock_state", "compile_fragment", "asm", "decl", "globallycoherent",
                                     "interface", "namespace", "cbuffer_", "auto", "case", "catch", "char", "class", "const_cast",
                                     "delete", "dynamic_cast", "enum", "explicit", "friend", "goto", "long", "mutable", "new",
                                     "operator", "private", "protected", "public", "reinterpret_cast", "short", "signed",
                                     "sizeof", "static_cast", "template", "this", "throw", "try", "typename", "union",
                                     "unsigned", "using", "virtual"};
    std::string code;
    for (std::size_t i = 0; i < src.size(); ++i) {   // without // comments and # lines (#line 1 "transition")
        const bool lineStart = i == 0 || src[i - 1] == '\n';
        if ((src[i] == '/' && i + 1 < src.size() && src[i + 1] == '/') || (lineStart && src[i] == '#')) {
            while (i < src.size() && src[i] != '\n') ++i;
        }
        if (i < src.size()) code += src[i];
    }
    std::string word;
    for (std::size_t i = 0; i <= code.size(); ++i) {
        const char c = i < code.size() ? code[i] : ' ';
        if (std::isalnum((unsigned char)c) || c == '_') {
            word += c;
            continue;
        }
        if (!word.empty())
            for (const char* r : reserved)
                if (word == r) return word;
        word.clear();
    }
    return "";
}

static void testAuroraPulse() {
    std::printf("aurora pulse\n");
    namespace as = ncap::aurora_sky;
    // Reading between bands like a clamped linear texture.
    const float b4[4] = {0, 1, 0.5f, 0.5f};
    as::Pulse p{b4, 4, 0.5f};
    CHECK(as::bandAt(p, 0.0f) == 0 && std::fabs(as::bandAt(p, 0.375f) - 1) < 1e-5f && std::fabs(as::bandAt(p, 0.25f) - 0.5f) < 1e-5f);
    CHECK(std::fabs(as::bandAt(p, 1.0f) - 0.5f) < 1e-5f && as::bandAt(as::Pulse{}, 0.5f) == 0);
    // Loud music lifts and brightens the curtains; silence leaves them low and dim.
    as::Settings s;
    s.stars = false;
    std::vector<float> loud(32, 0.9f), quiet(32, 0.0f);
    as::Pulse L{loud.data(), 32, 0.9f}, Q{quiet.data(), 32, 0.0f};
    auto lum = [&](const as::Pulse& pp, float v) {
        float sum = 0;
        for (int x = 0; x < 40; ++x) {
            const auto c = as::sample(s, x / 40.0f, v, 3, 1920, 1080, &pp);
            sum += 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b;
        }
        return sum / 40;
    };
    CHECK(lum(L, 0.35f) > lum(Q, 0.35f) * 2);   // higher up, there's light only when it's loud
    CHECK(lum(L, 0.45f) > lum(Q, 0.45f));
    // Bass on the left: the left lights, the right stays dimmer.
    std::vector<float> bass(32, 0.0f);
    for (int i = 0; i < 6; ++i) bass[(size_t)i] = 1;
    as::Pulse B{bass.data(), 32, 0.6f};
    float left = 0, right = 0;
    for (int y = 0; y < 20; ++y) {
        left += as::sample(s, 0.05f, 0.2f + y / 40.0f, 3, 1920, 1080, &B).g;
        right += as::sample(s, 0.9f, 0.2f + y / 40.0f, 3, 1920, 1080, &B).g;
    }
    CHECK(left > right * 1.5f);
    // Without a pulse it's the plain sky; the pulse shader reads its texture.
    const auto plain = as::sample(s, 0.4f, 0.5f, 3, 1920, 1080), plain2 = as::sample(s, 0.4f, 0.5f, 3, 1920, 1080, nullptr);
    CHECK(plain.r == plain2.r && plain.g == plain2.g);
    CHECK(as::shader(s, true).find("static const int PULSE = 1;") != std::string::npos && as::shader(s).find("static const int PULSE = 0;") != std::string::npos);

    // The aurora wave: kept in its settings; the ribbons swell with their band and light their line.
    as::Settings w = s;
    w.wave = true;
    CHECK(as::fromJson(as::toJson(w)).wave && !as::fromJson(as::toJson(s)).wave && !as::fromJson("{}").wave);
    CHECK(as::shader(w, true).find("static const int WAVE = 1;") != std::string::npos);
    CHECK(as::shader(w, false).find("static const int WAVE = 0;") != std::string::npos);   // a sky has no sound
    CHECK(as::shader(s, true).find("static const int WAVE = 0;") != std::string::npos);
    float swingQuiet = 0, swingLoud = 0;
    for (int x = 0; x < 200; ++x) {
        const float u = x / 200.0f;
        swingQuiet = std::max(swingQuiet, std::fabs(as::waveLine(0, u, 3, 0.0f) - 0.51f));
        swingLoud = std::max(swingLoud, std::fabs(as::waveLine(0, u, 3, 1.0f) - 0.51f));
    }
    CHECK(swingQuiet < 0.06f && swingLoud > 0.2f);
    // On the line it's bright; far above and below it, the night sky.
    const float onLine = as::waveLine(1, 0.3f, 3, 0.9f);
    const auto lit = as::sample(w, 0.3f, onLine, 3, 1920, 1080, &L);
    const auto dark = as::sample(w, 0.3f, 0.02f, 3, 1920, 1080, &L);
    CHECK(lit.r + lit.g + lit.b > (dark.r + dark.g + dark.b) * 4);
    // Loud is brighter than quiet along the line.
    float waveLoud = 0, waveQuiet = 0;
    for (int x = 0; x < 40; ++x) {
        const float u = x / 40.0f;
        const auto a = as::sample(w, u, as::waveLine(1, u, 3, 0.9f), 3, 1920, 1080, &L);
        const auto b = as::sample(w, u, as::waveLine(1, u, 3, 0.0f), 3, 1920, 1080, &Q);
        waveLoud += a.g, waveQuiet += b.g;
    }
    CHECK(waveLoud > waveQuiet * 1.5f);
    // Every aurora shader: no word Windows' compiler reserves, and written out whole (not cut off by its buffer).
    for (bool p2 : {false, true})
        for (bool wv : {false, true})
            for (bool stars : {false, true}) {
                as::Settings z = s;
                z.wave = wv;
                z.stars = stars;
                const std::string src = as::shader(z, p2);
                CHECK(hlslReservedWordIn(src).empty());
                CHECK(src.size() > 200 && src.substr(src.size() - 2) == "}\n");
            }
    // Not a pulse: the wave setting changes nothing.
    const auto skyW = as::sample(w, 0.4f, 0.5f, 3, 1920, 1080), skyP = as::sample(s, 0.4f, 0.5f, 3, 1920, 1080);
    CHECK(skyW.r == skyP.r && skyW.g == skyP.g && skyW.b == skyP.b);
}

static void testAuroraSweep() {
    std::printf("aurora sweep\n");
    namespace tr = ncap::transition;
    tr::Kind k;
    CHECK(tr::parse("aurora", k) && k == tr::Kind::Aurora && std::string(tr::key(tr::Kind::Aurora)) == "aurora");
    tr::Settings st;
    st.kind = tr::Kind::Aurora;
    st.direction = tr::Direction::Right;
    CHECK(tr::fromJson(tr::toJson(st)).kind == tr::Kind::Aurora);
    for (auto d : {tr::Direction::Left, tr::Direction::Right, tr::Direction::Up, tr::Direction::Down}) {
        // At the start the old scene everywhere and no light; at the end the new scene and no light.
        float maxStartTo = 0, maxStartLight = 0, minEndTo = 1, maxEndLight = 0;
        for (float u = 0; u <= 1.0001f; u += 0.05f)
            for (float v = 0; v <= 1.0001f; v += 0.05f) {
                const auto a = tr::aurora(u, v, 0, d), b = tr::aurora(u, v, 1, d);
                maxStartTo = std::max(maxStartTo, a.to), maxStartLight = std::max(maxStartLight, a.light);
                minEndTo = std::min(minEndTo, b.to), maxEndLight = std::max(maxEndLight, b.light);
            }
        CHECK(maxStartTo < 0.001f && maxStartLight < 0.02f && minEndTo > 0.999f && maxEndLight < 0.02f);
        // Halfway: a band of light crossing the middle, the new scene on the side it came from.
        float mid = 0;
        for (float t = 0; t <= 1.0001f; t += 0.01f) mid = std::max(mid, tr::aurora(t, t, 0.5f, d).light);
        CHECK(mid > 0.5f);
    }
    // Moving right: the left side turns over first.
    CHECK(tr::aurora(0.1f, 0.5f, 0.45f, tr::Direction::Right).to > 0.9f && tr::aurora(0.9f, 0.5f, 0.45f, tr::Direction::Right).to < 0.1f);
    CHECK(tr::aurora(0.9f, 0.5f, 0.45f, tr::Direction::Left).to > 0.9f && tr::aurora(0.1f, 0.5f, 0.45f, tr::Direction::Left).to < 0.1f);
    // Over time each point only goes from old to new.
    bool monotonic = true;
    float prev = 0;
    for (float p = 0; p <= 1.0001f; p += 0.01f) {
        const float to = tr::aurora(0.3f, 0.7f, p, tr::Direction::Down).to;
        monotonic = monotonic && to >= prev - 1e-4f;
        prev = to;
    }
    CHECK(monotonic);
    // The shader: a transition() with the brand's colours in it.
    const std::string h = tr::auroraShader(tr::Direction::Up, "#FF0000", "#0000FF");
    CHECK(h.find("float4 transition(float2 uv, float progress)") != std::string::npos && h.find("1.0000, 0.0000, 0.0000") != std::string::npos &&
          h.find("1 - uv.y, uv.x") != std::string::npos);
    CHECK(tr::auroraShader(tr::Direction::Left, "junk", "#12").find("0.2470") != std::string::npos);   // bad colours: the defaults
    // Built-in transition shaders, wrapped as they're compiled: no word Windows' compiler reserves.
    for (auto d : {tr::Direction::Left, tr::Direction::Right, tr::Direction::Up, tr::Direction::Down})
        CHECK(hlslReservedWordIn(tr::shaderSource(tr::auroraShader(d))).empty());
    CHECK(hlslReservedWordIn(tr::shaderSource(tr::exampleShader())).empty());
    CHECK(hlslReservedWordIn("float line = 1;") == "line" && hlslReservedWordIn("// a line\nfloat edge = 1;").empty());
}

static void testKeying() {
    std::printf("green screen\n");
    namespace kk = ncap::keying;
    kk::Key k;
    k.on = true;
    const kk::Params p = kk::params(k);
    auto px = [&](int r, int g, int b) { return kk::apply(r / 255.0f, g / 255.0f, b / 255.0f, p); };
    // The screen itself, lit brightly and in shadow: clear.
    CHECK(px(0, 177, 64).a < 0.01f && px(20, 210, 90).a < 0.01f && px(0, 110, 40).a < 0.05f);
    // Skin, hair, a red shirt, white, black, a blue jumper: kept.
    CHECK(px(224, 172, 140).a > 0.99f && px(60, 40, 30).a > 0.99f && px(200, 30, 40).a > 0.99f);
    CHECK(px(255, 255, 255).a > 0.99f && px(0, 0, 0).a > 0.99f && px(40, 60, 170).a > 0.99f);
    // Spill: a greenish edge keeps more of itself but loses green.
    const kk::Out edge = px(150, 200, 120);
    CHECK(edge.a > 0.5f && edge.g < 200 / 255.0f && edge.g - edge.r < (200 - 150) / 255.0f);
    // Similarity 0 keeps nearly everything; 100 takes more.
    kk::Key tight = k;
    tight.similarity = 0;
    tight.smoothness = 0;
    CHECK(kk::apply(20 / 255.0f, 210 / 255.0f, 90 / 255.0f, kk::params(tight)).a > 0.5f);
    // A blue screen.
    kk::Key blue = k;
    blue.colour = kk::kBlue;
    const kk::Params pb = kk::params(blue);
    CHECK(kk::apply(0, 71 / 255.0f, 187 / 255.0f, pb).a < 0.01f && kk::apply(0, 177 / 255.0f, 64 / 255.0f, pb).a > 0.99f);
    // Saved and read back; junk takes defaults; values clamped.
    k.similarity = 55;
    k.colour = {10, 200, 30, 255};
    CHECK(kk::fromJson(kk::toJson(k)) == k);
    CHECK(kk::fromJson("nope") == kk::Key{});
    const kk::Key c = kk::fromJson(R"({"on":true,"similarity":500,"colour":"#00FF0080"})");
    CHECK(c.on && c.similarity == 100 && c.colour == ncap::sourceutil::Rgba(0, 255, 0, 255));
}

static void testVoiceEffects() {
    std::printf("voice effects\n");
    using namespace ncap::dsp;
    const float rate = 48000;
    auto sine = [&](float hz, std::size_t frames, float amp = 0.5f) {
        std::vector<float> v(frames * 2);
        for (std::size_t i = 0; i < frames; ++i) v[i * 2] = v[i * 2 + 1] = amp * std::sin(2 * 3.14159265f * hz * (float)i / rate);
        return v;
    };
    // The strongest frequency in the second half (by a plain DFT over a range, every 2 Hz).
    auto peakHz = [&](const std::vector<float>& v, float from, float to) {
        const std::size_t n = v.size() / 2, start = n / 2, len = 8192;
        float best = 0, bestHz = 0;
        for (float hz = from; hz <= to; hz += 2) {
            double re = 0, im = 0;
            for (std::size_t i = 0; i < len; ++i) {
                const double w = 0.5 - 0.5 * std::cos(2 * 3.14159265 * (double)i / len);
                re += v[(start + i) * 2] * w * std::cos(2 * 3.14159265 * hz * (double)i / rate);
                im += v[(start + i) * 2] * w * std::sin(2 * 3.14159265 * hz * (double)i / rate);
            }
            const float m = (float)(re * re + im * im);
            if (m > best) best = m, bestHz = hz;
        }
        return bestHz;
    };
    auto rms = [](const std::vector<float>& v, std::size_t from) {
        double e = 0;
        for (std::size_t i = from * 2; i < v.size(); ++i) e += (double)v[i] * v[i];
        return std::sqrt(e / (double)(v.size() - from * 2));
    };
    CHECK(kTypes == 12 && std::string(key(Type::Reverb)) == "reverb" && std::string(label(Type::Radio)) == "Radio voice");
    Type t;
    CHECK(parse("pitch-shift", t) && t == Type::PitchShift && parse("plugin", t) && t == Type::Plugin);
    // Saved and read back.
    Chain c = {Filter::make(Type::Reverb), Filter::make(Type::PitchShift), Filter::make(Type::Radio)};
    c[1].values["semitones"] = 7;
    const Chain back = fromJson(toJson(c));
    CHECK(back.size() == 3 && back[1].get("semitones") == 7 && back[2].type == Type::Radio && describe(back[1]) == "Pitch shift: +7 semitones");
    // Pitch: an octave up and down, and a fifth.
    for (auto [st, want] : {std::pair<float, float>{12, 880}, {-12, 220}, {7, 659}}) {
        Filter f = Filter::make(Type::PitchShift);
        f.values["semitones"] = st;
        Processor p({f});
        std::vector<float> v = sine(440, 48000);
        p.process(v.data(), 48000);
        const float got = peakHz(v, 150, 1000);
        CHECK(std::fabs(got - want) < 12);
    }
    {   // 0 semitones: untouched
        Filter f = Filter::make(Type::PitchShift);
        f.values["semitones"] = 0;
        Processor p({f});
        std::vector<float> v = sine(440, 4800), w = v;
        p.process(v.data(), 4800);
        CHECK(v == w);
    }
    {   // Reverb: a click leaves a tail that dies away, and it stays finite on long loud input.
        Filter f = Filter::make(Type::Reverb);
        f.values["mix"] = 100;
        Processor p({f});
        std::vector<float> v(48000 * 2 * 3, 0.0f);
        v[0] = v[1] = 1.0f;
        p.process(v.data(), 48000 * 3);
        double early = 0, late = 0;
        for (std::size_t i = 4800 * 2; i < 24000 * 2; ++i) early += (double)v[i] * v[i];
        for (std::size_t i = 120000 * 2; i < 144000 * 2; ++i) late += (double)v[i] * v[i];
        CHECK(early > 1e-4 && late < early * 0.05);
        std::vector<float> loud = sine(200, 48000 * 4, 0.9f);
        p.process(loud.data(), 48000 * 4);
        bool finite = true;
        for (float x : loud) finite = finite && std::isfinite(x) && std::fabs(x) < 4;
        CHECK(finite);
    }
    {   // Radio: 100 Hz and 9 kHz cut hard, 1 kHz kept; static adds noise to silence.
        auto through = [&](float hz, float stat) {
            Filter f = Filter::make(Type::Radio);
            f.values["drive"] = 0;
            f.values["static"] = stat;
            Processor p({f});
            std::vector<float> v = hz > 0 ? sine(hz, 24000, 0.1f) : std::vector<float>(48000, 0.0f);
            p.process(v.data(), v.size() / 2);
            return rms(v, 4800);
        };
        const double mid = through(1000, 0);
        CHECK(20 * std::log10(through(100, 0) / mid) < -15 && 20 * std::log10(through(9000, 0) / mid) < -15);
        CHECK(through(0, 0) < 1e-6 && through(0, 50) > 1e-3);
    }
}

static void testSoundboard() {
    std::printf("soundboard\n");
    namespace sb = ncap::soundboard;
    CHECK(sb::starterPack().size() == 12);
    for (auto& st : sb::starterPack()) {
        const std::vector<float> s = sb::synth(st.id);
        float peak = 0;
        bool finite = true;
        for (float v : s) {
            peak = std::max(peak, std::fabs(v));
            finite = finite && std::isfinite(v);
        }
        const double secs = (double)s.size() / 2 / sb::kRate;
        CHECK(finite && s.size() % 2 == 0 && secs > 0.3 && secs < 3.5);
        CHECK(peak > 0.5f && peak < 0.9f);
        CHECK(std::fabs(s[0]) < 1e-3f && std::fabs(s[s.size() - 1]) < 1e-2f);   // no click at either end
        CHECK(sb::synth(st.id) == s);                                            // the same every time
    }
    CHECK(sb::synth("nope").empty());
    // Voices: several at once, restarting the same one, finishing, stopping.
    auto a = std::make_shared<const std::vector<float>>(std::vector<float>(2 * 100, 0.25f));
    auto b = std::make_shared<const std::vector<float>>(std::vector<float>(2 * 50, 0.5f));
    sb::Voices v;
    v.play(a);
    v.play(b, 0.5f);
    std::vector<float> out(2 * 40, 0.0f);
    v.mix(out.data(), 40);
    CHECK(v.playing() == 2 && std::fabs(out[0] - 0.5f) < 1e-6f);   // 0.25 + 0.5 x 0.5
    std::fill(out.begin(), out.end(), 0.0f);
    v.mix(out.data(), 40);   // b ends after 10 more frames
    CHECK(v.playing() == 1 && std::fabs(out[2 * 9] - 0.5f) < 1e-6f && std::fabs(out[2 * 10] - 0.25f) < 1e-6f);
    v.play(a);   // restart, not a second copy
    CHECK(v.playing() == 1);
    v.play(a, 1.0f, false);
    CHECK(v.playing() == 2);
    v.stopAll();
    CHECK(v.playing() == 0);
    std::fill(out.begin(), out.end(), 0.0f);
    v.mix(out.data(), 40);
    CHECK(out[0] == 0.0f);
}

static void testWizard() {
    std::printf("setup wizard\n");
    namespace wz = ncap::wizard;
    // The bandwidth test: the median after the first 3 seconds; dropped frames take some off.
    wz::TestResult t;
    t.connected = true;
    t.targetKbps = 8000;
    t.kbpsPerSecond = {500, 7000, 9000, 8000, 8100, 7900, 8000, 12000, 7950, 8050};
    CHECK(wz::sustainedKbps(t) == 8000);
    t.droppedFrames = 20;   // 2 a second: 85% - 4% = 81%
    CHECK(wz::sustainedKbps(t) == 6480);
    t.connected = false;
    CHECK(wz::sustainedKbps(t) == 0);
    wz::TestResult brief;
    brief.connected = true;
    brief.kbpsPerSecond = {1, 2, 3};
    CHECK(wz::sustainedKbps(brief) == 0);
    // Hardware encoder and a fast connection: 1080p60 at Twitch's 6000.
    wz::Machine hw{true, 8};
    wz::Plan p = wz::recommend(wz::Goal::Both, hw, 20000);
    CHECK(p.width == 1920 && p.height == 1080 && p.fps == 60 && p.streamKbps == 6000 && p.recordKbps == 40000 && !p.reasons.empty());
    // A slower connection: 75% minus audio, and the picture to suit.
    p = wz::recommend(wz::Goal::Stream, hw, 5000);
    CHECK(p.streamKbps == 3590 && p.width == 1280 && p.fps == 30 && p.recordKbps == 0);
    p = wz::recommend(wz::Goal::Stream, hw, 2000);
    CHECK(p.streamKbps == 1340 && p.width == 1280 && p.height == 720 && p.fps == 30);
    p = wz::recommend(wz::Goal::Stream, hw, 7000);
    CHECK(p.streamKbps == 5090 && p.width == 1280 && p.fps == 60);
    // No hardware encoder: the processor decides.
    p = wz::recommend(wz::Goal::Both, wz::Machine{false, 4}, 20000);
    CHECK(p.width == 1280 && p.fps == 30 && p.streamKbps == 6000);
    p = wz::recommend(wz::Goal::Record, wz::Machine{false, 16}, 0);
    CHECK(p.width == 1920 && p.fps == 30 && p.streamKbps == 0 && p.recordKbps == 20000);
    // Unknown connection: a safe start.
    p = wz::recommend(wz::Goal::Stream, hw, 0);
    CHECK(p.streamKbps == 4500 && p.width == 1280);
    // Recording only with a hardware encoder: generous.
    CHECK(wz::recommend(wz::Goal::Record, hw, 0).recordKbps == 50000);
}

static void testProfileNames() {
    std::printf("profile names\n");
    namespace pf = ncap::profiles;
    std::string why;
    CHECK(pf::validName("Streaming", {"Default"}, why));
    CHECK(!pf::validName("default", {"Default"}, why) && why == "there's one called that already");
    CHECK(!pf::validName("", {}, why) && !pf::validName("   ", {}, why) && !pf::validName("a/b", {}, why) && !pf::validName("x?", {}, why));
    CHECK(!pf::validName("Name.", {}, why) && !pf::validName(" Name", {}, why) && !pf::validName("con", {}, why) && !pf::validName("LPT1.txt", {}, why));
    CHECK(!pf::validName(std::string(41, 'a'), {}, why) && pf::validName(std::string(40, 'a'), {}, why));
    CHECK(pf::validName("Vertical (TikTok) 9:16", {}, why) == false);   // the colon
    CHECK(pf::validName("Vertical - TikTok", {}, why));
    CHECK(pf::uniqueName("Streaming", {"Default"}) == "Streaming" && pf::uniqueName("Streaming", {"streaming", "Streaming 2"}) == "Streaming 3");
    CHECK(pf::recordingName("Art stream", 2026, 11, 15, 14, 0, 5) == "Art stream 2026-11-15 14-00-05");
    CHECK(pf::recordingName("Default", 2026, 1, 2, 3, 4, 5) == "Recording 2026-01-02 03-04-05");
}

// The boxes in an MP4 (type -> payload, first match), walked from the top or inside a box.
static bool mp4Box(const ncap::media::Bytes& b, std::size_t from, std::size_t to, const char* type, std::size_t& at, std::size_t& len) {
    std::size_t p = from;
    while (p + 8 <= to) {
        std::uint64_t sz = ((std::uint32_t)b[p] << 24) | ((std::uint32_t)b[p + 1] << 16) | ((std::uint32_t)b[p + 2] << 8) | b[p + 3];
        std::size_t hdr = 8;
        if (sz == 1) {
            sz = 0;
            for (int i = 0; i < 8; ++i) sz = (sz << 8) | b[p + 8 + i];
            hdr = 16;
        }
        if (sz < hdr || p + sz > to) return false;
        if (std::memcmp(&b[p + 4], type, 4) == 0) {
            at = p + hdr;
            len = (std::size_t)sz - hdr;
            return true;
        }
        p += (std::size_t)sz;
    }
    return false;
}
static std::uint32_t be32(const ncap::media::Bytes& b, std::size_t p) {
    return ((std::uint32_t)b[p] << 24) | ((std::uint32_t)b[p + 1] << 16) | ((std::uint32_t)b[p + 2] << 8) | b[p + 3];
}

static void testMp4() {
    std::printf("mp4 copy\n");
    using namespace ncap;
    media::Bytes sps = {0x67, 0x64, 0x00, 0x28, 0xAC, 0xD9}, pps = {0x68, 0xEB, 0xE3, 0xCB};
    mkv::VideoTrack v;
    v.width = 1920, v.height = 1080, v.fps = 30;
    v.avcC = media::avcC(sps, pps);
    std::vector<mkv::AudioTrack> a = {{"Track 1", 48000, 2, media::aacConfig(48000, 2)}, {"Microphone", 48000, 2, media::aacConfig(48000, 2)}};
    auto frameData = [](int kind, int i) {
        media::Bytes d = {0, 0, 0, 4, (std::uint8_t)(kind == 0 ? (i % 30 == 0 ? 0x65 : 0x41) : 0x21), (std::uint8_t)i, (std::uint8_t)(i >> 8), (std::uint8_t)kind};
        for (int k = 0; k < (i % 7); ++k) d.push_back((std::uint8_t)(k * 13 + kind));
        return d;
    };
    auto makeMkv = [&](bool finish, mkv::MemorySink& sink) {
        mkv::Writer w;
        CHECK(w.begin(&sink, v, a, "NorthRay Capture test"));
        // 3 seconds: video at 30 fps (from 0), audio frames of 1024 samples (track 2 starts 0.5 s late).
        int vi = 0, ai[2] = {0, 0};
        for (std::int64_t us = 0; us < 3000000; us += 1000) {
            if (us >= (std::int64_t)vi * 1000000 / 30) {
                w.video((std::int64_t)vi * 1000000 / 30, vi % 30 == 0, frameData(0, vi));
                ++vi;
            }
            for (int t = 0; t < 2; ++t) {
                const std::int64_t start = t == 1 ? 500000 : 0;
                const std::int64_t at = start + (std::int64_t)ai[t] * 1024 * 1000000 / 48000;
                if (us >= at) {
                    w.audio(t, at, frameData(1 + t, ai[t]));
                    ++ai[t];
                }
            }
        }
        if (finish) CHECK(w.finish());
    };
    mkv::MemorySink full;
    makeMkv(true, full);
    mp4::MemoryInput in(full.bytes);
    mp4::Contents ct;
    std::string err;
    CHECK(mp4::scan(in, ct, err) && ct.tracks.size() == 3 && !ct.cutShort);
    CHECK(ct.tracks[0].video && ct.tracks[0].width == 1920 && ct.tracks[1].name == "Track 1" && ct.tracks[2].name == "Microphone");
    mkv::MemorySink out;
    std::vector<mp4::Chapter> ch = {{0, "Intro"}, {1500000, "Gameplay"}};
    int calls = 0;
    const mp4::Result r = mp4::remux(in, out, ch, [&](double) { ++calls; return true; });
    CHECK(r.ok && r.videoFrames == 90 && r.audioTracks == 2 && calls > 0);
    CHECK(r.durationUs > 2990000 && r.durationUs < 3100000);
    const media::Bytes& m = out.bytes;
    std::size_t at, len, mvAt, mvLen, mdAt, mdLen;
    CHECK(mp4Box(m, 0, m.size(), "ftyp", at, len) && at == 8);
    CHECK(mp4Box(m, 0, m.size(), "moov", mvAt, mvLen) && mp4Box(m, 0, m.size(), "mdat", mdAt, mdLen) && mvAt < mdAt);   // fast start
    // Three tracks; check each one's sizes and offsets point at exactly its frames' bytes.
    std::size_t p = mvAt, tracks = 0;
    std::vector<int> kinds;
    while (true) {
        std::size_t tAt, tLen;
        if (!mp4Box(m, p, mvAt + mvLen, "trak", tAt, tLen)) break;
        ++tracks;
        std::size_t mdia, mdiaL, minf, minfL, stbl, stblL, sz, szL, co, coL, hd, hdL;
        CHECK(mp4Box(m, tAt, tAt + tLen, "mdia", mdia, mdiaL) && mp4Box(m, mdia, mdia + mdiaL, "minf", minf, minfL) &&
              mp4Box(m, minf, minf + minfL, "stbl", stbl, stblL) && mp4Box(m, stbl, stbl + stblL, "stsz", sz, szL) &&
              mp4Box(m, stbl, stbl + stblL, "stco", co, coL) && mp4Box(m, mdia, mdia + mdiaL, "hdlr", hd, hdL));
        const bool video = std::memcmp(&m[hd + 8], "vide", 4) == 0;
        const int kind = video ? 0 : 1 + (int)kinds.size() - 1;
        kinds.push_back(kind);
        const std::uint32_t n = be32(m, sz + 8);
        CHECK(n == (video ? 90u : tracks == 2 ? 141u : 118u));
        bool same = true;
        for (std::uint32_t i = 0; i < n; ++i) {
            const std::uint32_t size = be32(m, sz + 12 + 4 * i), off = be32(m, co + 8 + 4 * i);
            const media::Bytes want = frameData(kind, (int)i);
            same = same && size == want.size() && off + size <= m.size() && std::equal(want.begin(), want.end(), m.begin() + off);
        }
        CHECK(same);
        if (video) {   // keyframes every 30 frames: 1, 31, 61
            std::size_t ss, ssL;
            CHECK(mp4Box(m, stbl, stbl + stblL, "stss", ss, ssL) && be32(m, ss + 4) == 3 && be32(m, ss + 8) == 1 && be32(m, ss + 12) == 31);
            std::size_t tk, tkL;
            CHECK(mp4Box(m, tAt, tAt + tLen, "tkhd", tk, tkL) && (be32(m, tk) & 0xFFFFFF) == 3);
        } else {
            CHECK(std::string(reinterpret_cast<const char*>(&m[hd + 24])) == (tracks == 2 ? "Track 1" : "Microphone"));
            std::size_t tk, tkL, ed, edL;
            CHECK(mp4Box(m, tAt, tAt + tLen, "tkhd", tk, tkL) && (be32(m, tk) & 0xFFFFFF) == (tracks == 2 ? 3u : 2u));   // only the first plays
            CHECK(mp4Box(m, tAt, tAt + tLen, "edts", ed, edL) == (tracks == 3));   // the late track waits 0.5 s
            if (tracks == 3) {
                std::size_t el, elL;
                CHECK(mp4Box(m, ed, ed + edL, "elst", el, elL) && be32(m, el + 4) == 2 && be32(m, el + 8) == 500 && be32(m, el + 12) == 0xFFFFFFFFu);
            }
        }
        p = tAt + tLen;
    }
    CHECK(tracks == 3);
    std::size_t ud, udL, cp, cpL;
    CHECK(mp4Box(m, mvAt, mvAt + mvLen, "udta", ud, udL) && mp4Box(m, ud, ud + udL, "chpl", cp, cpL) && m[cp + 8] == 2);

    // A recording cut short (no index, sizes unknown, the last frame half written) still converts.
    mkv::MemorySink cut;
    makeMkv(false, cut);
    cut.bytes.resize(cut.bytes.size() - 5);
    mp4::MemoryInput cin(cut.bytes);
    mp4::Contents cc;
    CHECK(mp4::scan(cin, cc, err) && cc.cutShort);
    mkv::MemorySink out2;
    const mp4::Result r2 = mp4::remux(cin, out2);
    CHECK(r2.ok && r2.videoFrames >= 89);
    // Not an MKV; cancelled.
    media::Bytes junk = {1, 2, 3, 4, 5, 6, 7, 8};
    mp4::MemoryInput jin(junk);
    mkv::MemorySink out3;
    CHECK(!mp4::remux(jin, out3).ok);
    mkv::MemorySink out4;
    const mp4::Result r4 = mp4::remux(in, out4, {}, [](double) { return false; });
    CHECK(!r4.ok && r4.error == "stopped");
    CHECK(mp4::mp4NameFor("C:\\Videos\\Stream 2026-11-15.MKV") == "C:\\Videos\\Stream 2026-11-15.mp4" && mp4::mp4NameFor("x.dir/file") == "x.dir/file.mp4");
}

static void testDucker() {
    std::printf("auto-duck\n");
    using namespace ncap::dsp;
    DuckSettings st;   // -12 dB, threshold -38, attack 80, hold 400, release 700
    Ducker d;
    // Quiet microphone: nothing changes.
    for (int i = 0; i < 50; ++i) {
        auto g = d.block(dbToLinear(-60), 10, st);
        CHECK(g.first == 1.0f && g.second == 1.0f);
    }
    // Talking: down to -12 dB within the attack time, smoothly (never a jump bigger than one step).
    float prev = 1;
    int blocks = 0;
    while (d.gainDb() > -11.99f && blocks < 100) {
        auto g = d.block(dbToLinear(-20), 10, st);
        CHECK(std::fabs(g.first - prev) < 1e-6f);   // each block starts where the last ended
        CHECK(linearToDb(g.first) - linearToDb(g.second) <= 12.0f * 10 / 80 + 0.01f);
        prev = g.second;
        ++blocks;
    }
    CHECK(blocks >= 7 && blocks <= 9 && d.ducking());   // 80 ms in 10 ms blocks
    // Stops talking: holds for 400 ms, then comes back over 700 ms.
    for (int i = 0; i < 39; ++i) d.block(dbToLinear(-60), 10, st);
    CHECK(d.gainDb() < -11.9f);
    blocks = 0;
    while (d.gainDb() < -0.01f && blocks < 200) {
        d.block(dbToLinear(-60), 10, st);
        ++blocks;
    }
    CHECK(blocks >= 70 && blocks <= 73 && !d.ducking());
    auto g = d.block(0, 10, st);
    CHECK(g.second == 1.0f);   // back to exactly unchanged
    // A short word mid-release ducks again straight away.
    for (int i = 0; i < 5; ++i) d.block(dbToLinear(-10), 10, st);
    CHECK(d.gainDb() < -5);
    // Amount 0 dB: never changes anything.
    Ducker z;
    DuckSettings none;
    none.amountDb = 0;
    for (int i = 0; i < 20; ++i) CHECK(z.block(1.0f, 10, none).second == 1.0f);
}

static void testChat() {
    std::printf("twitch chat\n");
    namespace ch = ncap::chat;
    ch::IrcLine l;
    // A real-shaped PRIVMSG with tags (escaped values), badges, colour and a /me action.
    CHECK(ch::parseLine("@badge-info=;badges=moderator/1,subscriber/12;color=#1E90FF;display-name=Owl\\sTest;id=abc-1;user-id=42 "
                        ":owltest!owltest@owltest.tmi.twitch.tv PRIVMSG #nightowl :\x01" "ACTION waves hello\x01\r\n", l));
    CHECK(l.command == "PRIVMSG" && l.params.size() == 2 && l.params[0] == "#nightowl" && l.tags["display-name"] == "Owl Test");
    ch::Event e = ch::interpret(l, 1000);
    CHECK(e.type == ch::Event::Chat && e.message.login == "owltest" && e.message.name == "Owl Test" && e.message.id == "abc-1");
    CHECK(e.message.userId == "42" && e.message.action && e.message.text == "waves hello");
    CHECK(e.message.colour == ncap::sourceutil::Rgba(0x1E, 0x90, 0xFF, 255));
    CHECK(e.message.badges.size() == 2 && e.message.badges[0] == "moderator" && e.message.badges[1] == "subscriber");
    CHECK(ch::unescapeTag("a\\:b\\\\c\\sd\\") == "a;b\\c d");
    // No colour, no display name; control characters cleaned.
    CHECK(ch::parseLine(":bob!bob@bob PRIVMSG #c :hi\tthere", l));
    e = ch::interpret(l, 2000);
    CHECK(e.type == ch::Event::Chat && e.message.name == "bob" && e.message.colour.a == 0 && e.message.text == "hi there");
    // Ping, reconnect, notice, broken lines.
    CHECK(ch::parseLine("PING :tmi.twitch.tv", l) && ch::interpret(l, 0).type == ch::Event::Ping && ch::interpret(l, 0).arg == "tmi.twitch.tv");
    CHECK(ch::parseLine(":tmi.twitch.tv RECONNECT", l) && ch::interpret(l, 0).type == ch::Event::Reconnect);
    CHECK(!ch::parseLine("", l) && !ch::parseLine("@a=b ", l));
    CHECK(ch::parseLine(":tmi.twitch.tv 001 justinfan123 :Welcome", l) && ch::interpret(l, 0).type == ch::Event::None);

    // The log: deletions, timeouts and bans, clears, and keeping only the newest.
    ch::Log log(3);
    auto msg = [&](const char* id, const char* uid, const char* text, std::int64_t at) {
        ch::Event x;
        x.type = ch::Event::Chat;
        x.message.id = id;
        x.message.userId = uid;
        x.message.login = std::string("u") + uid;
        x.message.text = text;
        x.message.atMs = at;
        return x;
    };
    CHECK(log.apply(msg("1", "7", "one", 0)) && log.apply(msg("2", "8", "two", 1000)) && log.apply(msg("3", "7", "three", 2000)));
    const unsigned v = log.version();
    CHECK(ch::parseLine("@login=u8;target-msg-id=2 :tmi.twitch.tv CLEARMSG #c :two", l) && log.apply(ch::interpret(l, 0)));
    CHECK(log.messages().size() == 2 && log.version() > v);
    CHECK(ch::parseLine("@target-msg-id=nope :tmi.twitch.tv CLEARMSG #c :x", l) && !log.apply(ch::interpret(l, 0)));
    CHECK(ch::parseLine("@ban-duration=600;target-user-id=7 :tmi.twitch.tv CLEARCHAT #c :u7", l) && log.apply(ch::interpret(l, 0)));
    CHECK(log.messages().empty());
    for (int i = 0; i < 5; ++i) log.apply(msg(std::to_string(i).c_str(), "9", "m", i * 1000));
    CHECK(log.messages().size() == 3 && log.messages().front().id == "2" && log.messages().back().id == "4");
    CHECK(ch::parseLine(":tmi.twitch.tv CLEARCHAT #c", l) && ch::interpret(l, 0).type == ch::Event::ClearAll && log.apply(ch::interpret(l, 0)));
    CHECK(log.messages().empty());

    // What's shown: the newest few, and fading.
    std::vector<ch::Message> all;
    for (int i = 0; i < 6; ++i) all.push_back(msg(std::to_string(i).c_str(), "1", "m", i * 10000).message);
    auto shown = ch::recent(all, 4, 0, 60000);
    CHECK(shown.size() == 4 && shown.front().id == "2" && shown.back().id == "5");
    shown = ch::recent(all, 4, 25, 60000);   // only the last 25 s: at 40 s and 50 s
    CHECK(shown.size() == 2 && shown.front().id == "4");
    CHECK(ch::recent(all, 4, 5, 60000).empty());

    // Channel names from what people type.
    CHECK(ch::channelFrom("NightOwl") == "nightowl" && ch::channelFrom("@nightowl") == "nightowl");
    CHECK(ch::channelFrom(" https://www.twitch.tv/NightOwl/ ") == "nightowl" && ch::channelFrom("twitch.tv/night_owl?x=1") == "night_owl");
    CHECK(ch::channelFrom("").empty() && ch::channelFrom("not a name").empty() && ch::channelFrom("youtube.com/@owl").empty());
    const auto lines = ch::loginLines("nightowl", 123);
    CHECK(lines.size() == 4 && lines[1] == "PASS SCHMOOPIIE" && lines[2] == "NICK justinfan10123" && lines[3] == "JOIN #nightowl");
    CHECK(ch::defaultColour("abc") == ch::defaultColour("abc") && ch::defaultColour("abc").a == 255);
    for (auto& m : ch::samples(0)) CHECK(m.name.rfind("Sample", 0) == 0);

    // The chat element in designs: saved, read back, follows the brand, counts as live.
    namespace dz = ncap::design;
    dz::Document d;
    dz::Element c;
    c.kind = dz::Kind::Chat;
    c.chatCount = 12;
    c.chatFade = 30;
    c.chatBubbles = false;
    c.chatNameColours = false;
    const std::string id = dz::add(d, c);
    CHECK(dz::usesChat(d) && dz::usesTime(d));
    const dz::Document back = dz::fromJson(dz::toJson(d));
    const dz::Element* b = back.find(id);
    CHECK(b && b->kind == dz::Kind::Chat && b->chatCount == 12 && b->chatFade == 30 && !b->chatBubbles && !b->chatNameColours && b->chatBubbleBrand == "panel");
    dz::Brand k = dz::defaultBrand();
    k.colours[4].colour = {1, 2, 3, 255};
    CHECK(dz::applyBrand(back, k).find(id)->chatBubble == ncap::sourceutil::Rgba(1, 2, 3, 210));
    // Where the bubbles sit: kept, a wrong one dropped (as the Align setting), old designs without it unchanged.
    CHECK(b->chatSide.empty());
    for (const char* side : {"left", "right", "mine"}) {
        dz::Document d2 = d;
        d2.find(id)->chatSide = side;
        CHECK(dz::fromJson(dz::toJson(d2)).find(id)->chatSide == side);
    }
    {
        std::string j = dz::toJson(d);
        const auto at = j.find("\"side\":\"\"");
        CHECK(at != std::string::npos);
        if (at != std::string::npos) j.replace(at, 9, "\"side\":\"middle\"");
        CHECK(dz::fromJson(j).find(id)->chatSide.empty());
    }
    bool tpl = false;
    for (auto& tp : dz::templates()) tpl = tpl || dz::usesChat(tp.doc);
    CHECK(tpl);
}

static void testBrandKit() {
    std::printf("brand kit\n");
    namespace dz = ncap::design;
    const dz::Brand def = dz::defaultBrand();
    CHECK(def.colours.size() == dz::brandKeys().size() && dz::brandColour(def, "primary") && !dz::brandColour(def, "nope"));
    // Round trip, and bad parts take the defaults.
    dz::Brand b = def;
    b.colours[0].colour = {255, 0, 0, 255};
    b.headingFont = "Georgia";
    b.fontFiles = {"C:\\Fonts\\Mine.ttf"};
    b.logo = "C:\\logo.png";
    CHECK(dz::brandFromJson(dz::toJson(b)) == b);
    const dz::Brand bad = dz::brandFromJson(R"({"colours":{"primary":"#00FF0080","text":"pink"},"headingFont":"brand:body","fontFiles":[1,""]})");
    CHECK(bad.colours[0].colour == ncap::sourceutil::Rgba(0, 255, 0, 255));   // made solid
    CHECK(bad.colours[2].colour == def.colours[2].colour && bad.headingFont == "Segoe UI" && bad.fontFiles.empty());
    CHECK(dz::brandFromJson("not json") == def);

    // Linking: matching colours (any see-through) and Segoe UI text.
    dz::Document d;
    dz::Element r;
    r.kind = dz::Kind::Rect;
    r.fill = dz::Fill::linear({{0, {0x3F, 0xCF, 0x8E, 0x55}}, {1, {1, 2, 3, 255}}}, 0);
    r.stroke = {0x7A, 0x5C, 0xFF, 255};
    r.shadow.colour = {0, 0, 0, 140};
    const std::string rid = dz::add(d, r);
    dz::Element t;
    t.kind = dz::Kind::Text;
    t.bold = true;
    t.fill = dz::Fill::solid({0xF4, 0xF7, 0xFB, 255});
    const std::string tid = dz::add(d, t);
    dz::Element p;
    p.kind = dz::Kind::Image;
    p.file = dz::kBrandLogo;
    const std::string pid = dz::add(d, p);
    CHECK(dz::usesBrand(d));   // the logo
    dz::linkToBrand(d, def);
    CHECK(d.find(rid)->fill.stops[0].brand == "primary" && d.find(rid)->fill.stops[1].brand.empty());
    CHECK(d.find(rid)->strokeBrand == "secondary" && d.find(rid)->shadow.brand.empty());
    CHECK(d.find(tid)->fill.brand == "text" && d.find(tid)->font == dz::kBrandHeading);
    // Saved and read back with the links.
    const dz::Document back = dz::fromJson(dz::toJson(d));
    CHECK(back.find(rid)->fill.stops[0].brand == "primary" && back.find(rid)->strokeBrand == "secondary" && back.find(tid)->fill.brand == "text");

    // Applying another kit: the colour changes, the see-through stays.
    const dz::Document a = dz::applyBrand(d, b);
    CHECK(a.find(rid)->fill.stops[0].colour == ncap::sourceutil::Rgba(255, 0, 0, 0x55));
    CHECK(a.find(rid)->fill.stops[1].colour == ncap::sourceutil::Rgba(1, 2, 3, 255));
    CHECK(a.find(tid)->font == "Georgia" && a.find(pid)->file == "C:\\logo.png");
    CHECK(a.find(rid)->stroke == def.colours[1].colour);
    // Unlinking keeps what's shown.
    const dz::Document u = dz::unlinkBrand(d, b);
    CHECK(!dz::usesBrand(u) && u.find(rid)->fill.stops[0].colour == ncap::sourceutil::Rgba(255, 0, 0, 0x55) && u.find(tid)->font == "Georgia");

    // Every template follows the kit, and the watermark uses the logo.
    // Every template follows the kit, but the bookish ones (0.17), which keep their parchment, ink and gold.
    for (auto& tp : dz::templates()) {
        const dz::Document shownDoc = tp.doc.writing.on ? dz::buildWritingCard(tp.doc, {{"book", "B"}}, {}) : tp.doc;   // (0.20)
        CHECK(dz::usesBrand(shownDoc) == (std::string(tp.group).rfind("Bookish", 0) != 0));
    }
    bool logo = false;
    for (auto& tp : dz::templates())
        for (auto& e : tp.doc.elements) logo = logo || e.file == dz::kBrandLogo;
    CHECK(logo);
}

static void testDesignLive() {
    std::printf("design timers, QR codes, icons\n");
    using namespace ncap::design;
    Element t;
    t.kind = Kind::Timer;
    t.timerMode = "countdown";
    t.timerSeconds = 300;
    Clock c;
    CHECK(timerText(t, c).text == "5:00" && !timerText(t, c).ended);
    c.elapsedMs = 200;
    CHECK(timerText(t, c).text == "5:00");          // 4:59.8 left still reads 5:00
    c.elapsedMs = 1000;
    CHECK(timerText(t, c).text == "4:59");
    c.elapsedMs = 299500;
    TimerShown s = timerText(t, c);
    CHECK(s.text == "0:01" && s.pulse > 1 && s.remainingMs == 500);
    c.elapsedMs = 290000;
    CHECK(timerText(t, c).pulse == 1 || timerText(t, c).pulse > 1);   // exactly 10 s left: at the edge
    c.elapsedMs = 280000;
    CHECK(timerText(t, c).pulse == 1);              // 20 s left: no pulse yet
    c.elapsedMs = 300000;
    s = timerText(t, c);
    CHECK(s.ended && s.text == "Starting now!" && s.remainingMs == 0);
    t.timerPulse = false;
    c.elapsedMs = 299500;
    CHECK(timerText(t, c).pulse == 1);
    t.text = "Starting in {time}";
    CHECK(timerText(t, c).text == "Starting in 0:01");
    t.text = "";
    t.timerSeconds = 3 * 3600 + 5;
    c.elapsedMs = 0;
    CHECK(timerText(t, c).text == "3:00:05");

    // Until a time of day: before it, after it (ended), and long after (tomorrow's).
    t.timerMode = "until";
    t.timerUntil = 20 * 60;   // 20:00
    c.localSeconds = 19 * 3600 + 58 * 60 + 30;
    CHECK(timerText(t, c).text == "1:30");
    c.localSeconds = 20 * 3600 + 5;
    CHECK(timerText(t, c).ended);
    t.timerUntil = 6 * 60;    // 06:00, asked at 20:00: tomorrow morning, 10 hours away
    CHECK(timerText(t, c).text == "9:59:55");

    t.timerMode = "stopwatch";
    c.elapsedMs = 61000;
    CHECK(timerText(t, c).text == "1:01");
    t.timerMode = "live";
    CHECK(timerText(t, c).text == "Not live");
    c.liveMs = 3723000;
    CHECK(timerText(t, c).text == "1:02:03");
    // 0.11: to the time set to go live, the planned length's remainder, the next stream.
    t.timerMode = "golive";
    CHECK(timerText(t, c).text == "No time set");
    c.goLiveInMs = 90000;
    CHECK(timerText(t, c).text == "1:30");
    c.goLiveInMs = 0;
    CHECK(timerText(t, c).ended && timerText(t, c).text == "Starting now!");
    t.timerMode = "remaining";
    CHECK(timerText(t, c).text == "No length set");
    c.plannedMs = 2 * 3600000;
    c.liveMs = -1;
    CHECK(timerText(t, c).text == "2:00:00");          // not live yet: the whole length
    c.liveMs = 3600000 + 59 * 60000;
    CHECK(timerText(t, c).text == "1:00");             // a minute left
    c.liveMs = 3 * 3600000;
    CHECK(timerText(t, c).ended);
    t.timerMode = "next";
    CHECK(timerText(t, c).text == "To be announced");
    c.nextText = "Sat 22 Nov, 19:00";
    t.text = "Next stream: {time}";
    CHECK(timerText(t, c).text == "Next stream: Sat 22 Nov, 19:00");
    t.text = "";
    // 0.13: Writing Studio's sprint, and designs shown only during sprints or celebrations.
    t.timerMode = "sprint";
    CHECK(timerText(t, c).text == "No sprint");
    c.sprintLeftMs = 61000;
    CHECK(timerText(t, c).text == "1:01");
    {
        Document sd;
        sd.onlyWhileSprint = true;
        Clock none;
        CHECK(!shownNow(sd, none) && shownNow(sd, c) && usesTime(sd));
        Document cd;
        cd.onlyCelebrating = true;
        Clock cel;
        CHECK(!shownNow(cd, cel));
        cel.celebrateMs = 1000;
        CHECK(shownNow(cd, cel));
        cel.celebrateMs = kCelebrationMs + 1;
        CHECK(!shownNow(cd, cel));
        Document plain;
        CHECK(shownNow(plain, none) && !usesTime(plain));
        const Document back = fromJson(toJson(sd));
        CHECK(back.onlyWhileSprint && !back.onlyCelebrating && fromJson(toJson(cd)).onlyCelebrating);
        // Every timer mode survives saving (golive, remaining and next didn't before 0.13).
        for (const char* m : {"golive", "remaining", "next", "sprint", "clock"}) {
            Document md;
            Element te;
            te.kind = Kind::Timer;
            te.timerMode = m;
            add(md, te);
            CHECK(fromJson(toJson(md)).elements[0].timerMode == m);
        }
        bool found = false;
        for (auto& tp : templates()) if (std::string(tp.id) == "writing") found = tp.doc.writing.on && usesTime(tp.doc);
        CHECK(found);
    }
    {
        // 0.14: several elements: joint box, align, distribute, groups, guides and the grid.
        Document md;
        Element a, b2, c2;
        a.x = 10, a.y = 10, a.w = 100, a.h = 50;
        b2.x = 300, b2.y = 40, b2.w = 50, b2.h = 50;
        c2.x = 200, c2.y = 100, c2.w = 20, c2.h = 20;
        const std::string ia = add(md, a), ib = add(md, b2), ic = add(md, c2);
        const ncap::design::Box jb = boundsOf(md, {ia, ib, ic});
        CHECK(jb.x == 10 && jb.y == 10 && jb.w == 340 && jb.h == 110);
        CHECK(align(md, {ia, ib, ic}, "left") && md.find(ib)->x == 10 && md.find(ic)->x == 10);
        CHECK(align(md, {ia, ib}, "bottom") && md.find(ia)->y == 40 && md.find(ib)->y == 40);
        CHECK(align(md, {ic}, "centre") && md.find(ic)->x == (1920 - 20) / 2);   // one alone: to the page
        md.find(ia)->x = 0, md.find(ib)->x = 500, md.find(ic)->x = 120;
        CHECK(distribute(md, {ia, ib, ic}, true));
        // widths 100, 20, 50 over 0..550: gaps (550 - 170) / 2 = 190
        CHECK(md.find(ia)->x == 0 && md.find(ic)->x == 290 && md.find(ib)->x == 500);
        CHECK(!distribute(md, {ia, ib}, true));
        const std::string g = group(md, {ia, ic});
        CHECK(!g.empty() && members(md, g).size() == 2 && pick(md, ia).size() == 2 && pick(md, ib).size() == 1);
        CHECK(md.indexOf(ia) + 1 == md.indexOf(ic));                       // gathered together
        // A group lines up as one.
        const float before = md.find(ic)->x - md.find(ia)->x;
        align(md, {ia, ic, ib}, "right");
        CHECK(md.find(ic)->x - md.find(ia)->x == before);
        const Document gb = fromJson(toJson(md));
        CHECK(gb.find(ia)->group == g && members(gb, g).size() == 2);
        ungroup(md, g);
        CHECK(md.find(ia)->group.empty() && pick(md, ia).size() == 1);
        // Guides and the grid.
        Document sd2;
        sd2.guidesX = {333};
        sd2.grid = 20;
        const Snapped sn = snap(sd2, std::vector<std::string>{}, ncap::design::Box{330, 47, 100, 100}, 6);
        CHECK(sn.box.x == 333 && sn.guidesX.size() == 1 && sn.box.y == 40);   // to the guide; y to the grid
        const Document sb = fromJson(toJson(sd2));
        CHECK(sb.grid == 20 && sb.guidesX == std::vector<float>{333});
    }
    c = Clock{};
    t.timerMode = "clock";
    c.localSeconds = 9 * 3600 + 5 * 60 + 59;
    c.dateText = "Sun 15 Nov";
    CHECK(timerText(t, c).text == "09:05");
    t.timerDate = true;
    CHECK(timerText(t, c).text == "09:05\nSun 15 Nov");

    // Saved and read back; usesTime.
    Document d;
    t.timerScene = "s7";
    const std::string id = add(d, t);
    CHECK(d.find(id)->name == "Timer" && usesTime(d));
    const Document back = fromJson(toJson(d));
    CHECK(back.elements == d.elements);
    d.find(id)->visible = false;
    CHECK(!usesTime(d));
    CHECK(fromJson(R"({"elements":[{"kind":"timer","id":"e1","timer":{"mode":"bogus","seconds":-5}}]})").elements[0].timerMode == "countdown");

    // QR codes: square, odd-sized, with the three finder patterns in their corners.
    const auto q = qrModules("https://northray.example/download");
    CHECK(!q.empty() && q.size() == q[0].size() && q.size() % 4 == 1 && q.size() >= 21);
    const std::size_t n = q.size();
    auto finder = [&](std::size_t x0, std::size_t y0) {
        for (std::size_t i = 0; i < 7; ++i)
            if (!q[y0][x0 + i] || !q[y0 + 6][x0 + i] || !q[y0 + i][x0] || !q[y0 + i][x0 + 6]) return false;   // the dark ring
        return !q[y0 + 1][x0 + 1] && q[y0 + 3][x0 + 3];   // light inside it, dark centre
    };
    CHECK(finder(0, 0) && finder(n - 7, 0) && finder(0, n - 7));
    CHECK(qrModules("").empty() && qrModules(std::string(2000, 'x')).empty());
    CHECK(qrModules("a") != q);

    // Icons: each parses to closed figures within its 24 x 24 box.
    CHECK(icons().size() >= 16 && iconById("star") && !iconById("nope"));
    for (auto& ic : icons()) {
        const auto figs = iconFigures(ic.path);
        CHECK(!figs.empty());
        for (auto& f : figs) {
            CHECK(f.size() >= 3);
            for (auto& [x, y] : f) CHECK(x >= -0.01f && x <= 24.01f && y >= -0.01f && y <= 24.01f);
        }
    }
    CHECK(iconFigures("M 1 1 L 2").size() == 1);   // stops at bad input, keeps what it had
}

static void testDesignPictures() {
    std::printf("design pictures: crop, shapes, filters\n");
    using namespace ncap::design;
    // Cropping: at zoom 1 a wide picture in a square box shows its middle square; zoomed in, less of it; moved, kept inside.
    auto near = [](float u, float v) { return std::fabs(u - v) < 0.01f; };
    Area a = pictureArea(2000, 1000, 300, 300, 1, 0.5f, 0.5f);
    CHECK(near(a.x, 500) && near(a.y, 0) && near(a.w, 1000) && near(a.h, 1000));
    a = pictureArea(2000, 1000, 300, 300, 2, 0.5f, 0.5f);
    CHECK(near(a.w, 500) && near(a.h, 500) && near(a.x, 750) && near(a.y, 250));
    a = pictureArea(2000, 1000, 300, 300, 2, 0.0f, 0.0f);   // the top-left corner, no further
    CHECK(a.x == 0 && a.y == 0);
    a = pictureArea(2000, 1000, 300, 300, 2, 1.0f, 1.0f);
    CHECK(a.x + a.w == 2000 && a.y + a.h == 1000);
    a = pictureArea(2000, 1000, 300, 300, 99, std::nanf(""), 2);   // zoom clamped to 8, nonsense focus centred
    CHECK(std::fabs(a.w - 125) < 0.01f && std::fabs(a.x + a.w / 2 - 1000) < 0.01f && a.y + a.h == 1000);
    a = pictureArea(0, 1000, 300, 300, 1, 0.5f, 0.5f);
    CHECK(a.w == 0);
    // The box's shape is kept: a wide box shows a wide part.
    a = pictureArea(1000, 1000, 400, 100, 1, 0.5f, 0.5f);
    CHECK(a.w == 1000 && a.h == 250 && a.y == 375);
    // Dragging: the picture follows the pointer (so the focus moves the other way) and stops at the edges.
    float fx = 0.5f, fy = 0.5f;
    panPicture(2000, 1000, 300, 300, 2, fx, fy, 30, 0);   // 30 box px right = 50 picture px: the focus 50 px left
    CHECK(std::fabs(fx * 2000 - 950) < 0.01f && fy == 0.5f);
    panPicture(2000, 1000, 300, 300, 2, fx, fy, 100000, -100000);
    CHECK(std::fabs(fx * 2000 - 250) < 0.01f && std::fabs(fy * 1000 - 750) < 0.01f);   // as far as it goes
    float gx = 0.5f, gy = 0.5f;
    panPicture(2000, 1000, 300, 300, 1, gx, gy, 0, 50);   // at zoom 1 a wide picture can't move up or down
    CHECK(near(gy, 0.5f));

    // Shapes: inside their box, the areas they should have, and none for an unknown key.
    auto area = [](const std::vector<std::pair<float, float>>& p) {
        double s = 0;
        for (size_t i = 0; i < p.size(); ++i) {
            const auto [x0, y0] = p[i];
            const auto [x1, y1] = p[(i + 1) % p.size()];
            s += (double)x0 * y1 - (double)x1 * y0;
        }
        return std::fabs(s) / 2;
    };
    for (auto& k : maskKeys()) {
        const auto p = maskOutline(k, 200, 100);
        CHECK(p.size() >= 4);
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (auto [x, y] : p) {
            CHECK(x >= -0.01f && x <= 200.01f && y >= -0.01f && y <= 100.01f);
            x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
        }
        CHECK(x0 < 0.5f && x1 > 199.5f && y0 < 0.5f && y1 > 99.5f);   // each fills its box
    }
    CHECK(std::fabs(area(maskOutline("circle", 200, 100)) / 20000 - 3.14159 / 4) < 0.01);
    CHECK(std::fabs(area(maskOutline("diamond", 200, 100)) / 20000 - 0.5) < 1e-6);
    CHECK(std::fabs(area(maskOutline("hexagon", 200, 100)) / 20000 - 0.75) < 1e-6);
    const double arch = area(maskOutline("arch", 100, 200)) / 20000;   // a 50-radius half circle on a 150-high body
    CHECK(std::fabs(arch - (100 * 150 + 3.14159 * 50 * 50 / 2) / 20000) < 0.01);
    CHECK(area(maskOutline("star", 100, 100)) < 5000 && area(maskOutline("heart", 100, 100)) > 4000);
    CHECK(maskOutline("blob", 100, 100).empty() && maskOutline("circle", 0, 100).empty() && maskOutline("", 10, 10).empty());

    // Filters.
    auto px = [](std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t al) { return std::vector<std::uint8_t>{r, g, b, al}; };
    std::vector<std::uint8_t> p = px(100, 150, 200, 77);
    applyFilters(p, 1, 1, Filters{}, 0);
    CHECK(p == px(100, 150, 200, 77));   // none: untouched
    Filters f;
    f.saturation = 0;
    applyFilters(p, 1, 1, f, 0);
    CHECK(p[0] == p[1] && p[1] == p[2] && p[3] == 77 && std::abs((int)p[0] - 143) <= 1);   // grey at its luma, alpha kept
    p = px(100, 150, 200, 255);
    Filters br;
    br.brightness = 20;
    applyFilters(p, 1, 1, br, 0);
    CHECK(p[0] == 151 && p[1] == 201 && p[2] == 251);
    p = px(100, 128, 200, 255);
    Filters ct;
    ct.contrast = 50;
    applyFilters(p, 1, 1, ct, 0);
    CHECK(p[0] < 100 && p[1] == 128 && p[2] > 200);   // away from the middle, the middle stays
    p = px(10, 20, 30, 255);
    Filters ti;
    ti.tint = {200, 100, 50, 0};
    ti.tintAmount = 100;
    applyFilters(p, 1, 1, ti, 0);
    CHECK(p == px(200, 100, 50, 255));
    ti.tintAmount = 50;
    p = px(0, 0, 0, 255);
    applyFilters(p, 1, 1, ti, 0);
    CHECK(p == px(100, 50, 25, 255));
    // Blur spreads a white dot over a black picture, keeps the total light, and leaves a flat picture flat.
    {
        const int W = 21, H = 21;
        std::vector<std::uint8_t> img((size_t)W * H * 4, 0);
        for (size_t i = 3; i < img.size(); i += 4) img[i] = 255;
        img[((size_t)10 * W + 10) * 4] = 255;
        Filters bl;
        bl.blur = 6;
        applyFilters(img, W, H, bl, 6);
        long total = 0;
        for (size_t i = 0; i < img.size(); i += 4) total += img[i];
        CHECK(img[((size_t)10 * W + 10) * 4] < 255 && img[((size_t)10 * W + 12) * 4] > 0 && std::abs(total - 255) < 40);
        CHECK(img[((size_t)10 * W + 9) * 4] == img[((size_t)10 * W + 11) * 4]);   // even both ways
        std::vector<std::uint8_t> flat((size_t)W * H * 4, 90);
        applyFilters(flat, W, H, bl, 6);
        bool same = true;
        for (auto v : flat) same = same && v == 90;
        CHECK(same);
        // See-through pixels don't darken the edges of what's next to them (premultiplied blur).
        std::vector<std::uint8_t> half((size_t)W * H * 4, 0);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < 10; ++x) {
                const size_t i = ((size_t)y * W + x) * 4;
                half[i] = 255, half[i + 1] = 255, half[i + 2] = 255, half[i + 3] = 255;
            }
        applyFilters(half, W, H, bl, 6);
        const size_t edge = ((size_t)10 * W + 11) * 4;
        CHECK(half[edge + 3] > 0 && half[edge + 3] < 255 && half[edge] == 255);
    }
    std::vector<std::uint8_t> wrong(7, 1);
    applyFilters(wrong, 1, 1, f, 0);   // wrong size: left alone
    CHECK(wrong == std::vector<std::uint8_t>(7, 1));
    for (auto& look : filterLooks()) CHECK(look.filters.any() && std::string(look.name).size() > 2);

    // Saved and read back; nonsense dropped; untouched pictures write nothing new.
    Document d;
    Element e;
    e.id = "p1";
    e.kind = Kind::Image;
    e.file = "C:/x.png";
    e.picZoom = 2.5f, e.picX = 0.2f, e.picY = 0.9f;
    e.mask = "heart";
    e.filters = filterLooks()[1].filters;
    d.elements.push_back(e);
    Element plain = e;
    plain.id = "p2";
    plain.picZoom = 1, plain.picX = 0.5f, plain.picY = 0.5f, plain.mask.clear(), plain.filters = {};
    d.elements.push_back(plain);
    const std::string js = toJson(d);
    CHECK(js.find("\"picture\"") == js.rfind("\"picture\""));
    const Document back = fromJson(js);
    CHECK(back.elements[0] == e && back.elements[1] == plain);
    const Document bad = fromJson(
        R"({"elements":[{"id":"q","kind":"image","picture":{"zoom":50,"x":-3,"mask":"octopus","filters":{"saturation":900,"blur":-2,"tintAmount":"lots"}}}]})");
    CHECK(bad.elements.size() == 1 && bad.elements[0].picZoom == 8 && bad.elements[0].picX == 0 && bad.elements[0].mask.empty());
    CHECK(bad.elements[0].filters.saturation == 200 && bad.elements[0].filters.blur == 0 && bad.elements[0].filters.tintAmount == 0);
}

static void testTemplateLooks() {
    std::printf("templates in two looks\n");
    using namespace ncap::design;
    // Every aurora writing, chat and now-playing template has a bookish twin showing the same details.
    auto placeholders = [](const Document& d) {
        std::set<std::string> out;
        for (auto& e : d.elements)
            for (const std::string* t : {&e.text, &e.file}) {
                std::size_t p = 0;
                while ((p = t->find('{', p)) != std::string::npos) {
                    const std::size_t q = t->find('}', p);
                    if (q == std::string::npos) break;
                    out.insert(t->substr(p, q - p + 1));
                    p = q;
                }
            }
        return out;
    };
    int twins = 0;
    // A Writing card is compared as it's shown with every part filled in (0.20).
    const std::vector<std::pair<std::string, std::string>> sample = {
        {"book", "Dragonfall"}, {"series", "The Harbour Lights"}, {"chapter", "The Forge"}, {"status", "Draft"}, {"today", "1,200 words"},
        {"viewpoint", "Ada"}, {"viewpointpic", "a.png"}, {"cast1", "Ada"}, {"cast1pic", "a.png"}, {"cast2", "Tom"}, {"streamline", "300 words"},
        {"celebration", "Done!"}};
    design::Clock busy;
    busy.sprintLeftMs = 60000;
    busy.celebrateMs = 100;
    auto shown = [&](const Document& d) { return d.writing.on ? buildWritingCard(d, sample, busy) : d; };
    for (const char* id : {"chat-box", "now-playing", "writing"}) {
        const Template *a = nullptr, *b = nullptr;
        for (auto& t : templates()) {
            if (std::string(t.id) == id) a = &t;
            if (std::string(t.id) == std::string(id) + "-bookish") b = &t;
        }
        CHECK(a && b);
        if (!a || !b) continue;
        ++twins;
        const Document ad = shown(a->doc), bd = shown(b->doc);
        CHECK(placeholders(ad) == placeholders(bd));
        CHECK(a->doc.onlyWhileSprint == b->doc.onlyWhileSprint && a->doc.onlyCelebrating == b->doc.onlyCelebrating &&
              a->doc.onlyWhilePlaying == b->doc.onlyWhilePlaying);
        CHECK(usesChat(a->doc) == usesChat(b->doc));
        bool serif = false, aroundCircle = false, arched = false, inside = true;
        for (auto& e : bd.elements) {
            serif = serif || e.font == "Georgia";
            arched = arched || e.mask == "arch";
            inside = inside && (e.clipW > 0 || (e.x >= -0.5f && e.y >= -0.5f && e.x + e.w <= bd.width + 0.5f && e.y + e.h <= bd.height + 0.5f));
        }
        for (auto& e : ad.elements) aroundCircle = aroundCircle || e.mask == "circle";
        CHECK(serif && inside);
        // Portraits: round in aurora, arched in bookish.
        const bool portraits = placeholders(ad).count("{viewpointpic}") || placeholders(ad).count("{cast1pic}");
        CHECK(!portraits || (aroundCircle && arched));
        for (auto& e : ad.elements)   // nothing of aurora's light spills off its page
            CHECK(e.clipW > 0 || (e.x >= -0.5f && e.y >= -0.5f && e.x + e.w <= ad.width + 0.5f && e.y + e.h <= ad.height + 0.5f));
    }
    CHECK(twins == 3);
    // Since 0.18 everything but the logo watermark has a bookish twin (same details), and the facecam frames share
    // their opening, which scene templates fit the camera into.
    for (auto& t : templates()) {
        const std::string id = t.id;
        if (id == "logo-watermark" || id.size() > 8 && id.substr(id.size() - 8) == "-bookish") continue;
        const Template* b = nullptr;
        for (auto& u : templates())
            if (std::string(u.id) == id + "-bookish") b = &u;
        CHECK(b != nullptr);
        if (!b) {
            std::printf("  no bookish %s\n", id.c_str());
            continue;
        }
        // Everything the aurora one shows (the bookish holding screens add your name), at the same width (the bookish cast
        // list is taller, for its arched portraits).
        const auto pa = placeholders(shown(t.doc)), pb = placeholders(shown(b->doc));
        CHECK(std::includes(pb.begin(), pb.end(), pa.begin(), pa.end()) && t.doc.width == b->doc.width);
        bool serif = false;
        for (auto& e : shown(b->doc).elements) serif = serif || e.font == "Georgia";
        CHECK(serif);
        if (id == "facecam-frame") {
            const Element &fa = t.doc.elements.front(), &fb = b->doc.elements.front();
            CHECK(fa.name == "Frame" && fb.name == "Frame" && fa.x == fb.x && fa.y == fb.y && fa.w == fb.w && fa.h == fb.h);
        }
    }
    // Writing progress keeps its chapter words, so the 0.10.28 upgrade leaves both alone.
    for (auto& t : templates())
        if (std::string(t.id).rfind("writing-progress", 0) == 0) {
            Document d = t.doc;
            CHECK(!addChapterWords(d));
        }
    // Groups stay together in order.
    int last = -1;
    for (auto& t : templates()) {
        const std::string g = t.group;
        const int rank = g == "Holding screens" ? 0 : g == "On stream" ? 1 : g == "Writing" ? 2 : g.rfind("Bookish", 0) == 0 ? 3 : 4;
        CHECK(rank >= last);
        last = rank;
    }
}

static void testDesignEffects() {
    std::printf("design effects: gradient stops, glow\n");
    using namespace ncap::design;
    // Stops on the bar.
    Fill f = Fill::linear({{0, {0, 0, 0, 255}, ""}, {1, {200, 100, 0, 255}, "primary"}}, 0);
    const int a = addStop(f, 0.5f);
    CHECK(a == 1 && f.stops.size() == 3 && f.stops[1].at == 0.5f);
    CHECK(f.stops[1].colour == (Rgba{100, 50, 0, 255}) && f.stops[1].brand.empty());   // the gradient's own colour there
    CHECK(colourAt(f, 0.25f) == colourAt(Fill::linear({{0, {0, 0, 0, 255}, ""}, {1, {200, 100, 0, 255}, ""}}, 0), 0.25f));   // nothing changed
    // Moving past another keeps them in order; the index follows the stop.
    f.stops[1].colour = {9, 9, 9, 255};
    const int m = moveStop(f, 1, 0.95f);
    CHECK(m == 1 && f.stops[1].at == 0.95f && f.stops[1].colour == (Rgba{9, 9, 9, 255}));
    const int m2 = moveStop(f, 0, 2.0f);   // clamped to the end, after the others there
    CHECK(m2 == 2 && f.stops[2].at == 1.0f && f.stops[2].colour == (Rgba{0, 0, 0, 255}) && f.stops[1].brand == "primary");
    for (std::size_t i = 1; i < f.stops.size(); ++i) CHECK(f.stops[i - 1].at <= f.stops[i].at);
    CHECK(moveStop(f, 7, 0.5f) == -1 && moveStop(f, -1, 0.5f) == -1);
    CHECK(moveStop(f, 0, std::nanf("")) == 0 && f.stops[0].at == 0.95f);   // nonsense leaves it
    // Nearest stop.
    CHECK(stopNear(f, 0.93f, 0.05f) == 0 && stopNear(f, 0.5f, 0.05f) == -1);
    CHECK(stopNear(f, 1.0f, 0.01f) == 2);   // two at 1.0: the later one, drawn on top
    // Removing: never below two.
    CHECK(removeStop(f, 0) && f.stops.size() == 2);
    CHECK(!removeStop(f, 0) && f.stops.size() == 2);
    CHECK(!removeStop(f, 5));
    // At most kMaxStops; solids aren't gradients.
    Fill many = Fill::linear({{0, {0, 0, 0, 255}, ""}, {1, {255, 255, 255, 255}, ""}}, 0);
    while (addStop(many, 0.3f) >= 0) {}
    CHECK(many.stops.size() == kMaxStops);
    Fill solid = Fill::solid({1, 2, 3, 255});
    CHECK(addStop(solid, 0.5f) == -1 && moveStop(solid, 0, 0.5f) == -1 && !removeStop(solid, 0) && stopNear(solid, 0, 1) == -1);

    // Glow level: none at 0, all at 1, strength 1 unchanged, stronger spreads further, never over 1.
    CHECK(glowLevel(0, 3) == 0 && glowLevel(1, 0.25f) == 1 && glowLevel(-1, 2) == 0 && glowLevel(std::nanf(""), 2) == 0);
    CHECK(std::fabs(glowLevel(0.4f, 1) - 0.4f) < 1e-6f);
    CHECK(glowLevel(0.2f, 3) > glowLevel(0.2f, 1.5f) && glowLevel(0.2f, 1.5f) > glowLevel(0.2f, 1) && glowLevel(0.2f, 0.5f) < 0.2f);
    for (float s : {0.25f, 1.0f, 4.0f, 99.0f})
        for (float c = 0; c <= 1.0f; c += 0.05f) CHECK(glowLevel(c, s) >= 0 && glowLevel(c, s) <= 1);
    CHECK(glowLevel(0.5f, 99) == glowLevel(0.5f, 4));   // clamped

    // Growing an outline from the letters' coverage: exact distances, a soft one-pixel edge.
    {
        const int W = 21, H = 15;
        std::vector<std::uint8_t> cov((size_t)W * H, 0);
        cov[(size_t)7 * W + 10] = 255;   // one dot at (10, 7)
        cov[(size_t)0 * W + 0] = 100;    // under half covered: kept as it is, not grown from
        const auto g = grow(cov, W, H, 3);
        auto at = [&](int x, int y) { return (int)g[(size_t)y * W + x]; };
        CHECK(at(10, 7) == 255 && at(12, 7) == 255 && at(10, 9) == 255);   // 2 away: fully within 3
        CHECK(at(12, 9) >= 165 && at(12, 9) <= 175);   // 2.83 away: in the soft edge (3.5 - 2.83)
        CHECK(at(13, 7) == 128 || at(13, 7) == 127);   // exactly 3 away: half
        CHECK(at(10, 11) == 0 && at(14, 7) == 0 && at(13, 10) == 0);   // 4 and 4.24 away
        CHECK(at(0, 0) == 100 && at(1, 0) == 0);
        // Symmetric all round, and the same along columns and rows.
        for (int dy = -4; dy <= 4; ++dy)
            for (int dx = -4; dx <= 4; ++dx) CHECK(at(10 + dx, 7 + dy) == at(10 - dx, 7 - dy) && at(10 + dx, 7 + dy) == at(10 + dy, 7 + dx));
        // Against brute force on a scattered shape.
        std::vector<std::uint8_t> s((size_t)W * H, 0);
        for (auto [x, y] : std::vector<std::pair<int, int>>{{2, 2}, {3, 2}, {15, 12}, {8, 6}, {9, 7}, {18, 1}}) s[(size_t)y * W + x] = 200;
        const auto gs = grow(s, W, H, 2.5f);
        bool same = true;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                float best = 1e9f;
                for (int yy = 0; yy < H; ++yy)
                    for (int xx = 0; xx < W; ++xx)
                        if (s[(size_t)yy * W + xx] >= 128) best = std::min(best, std::hypot((float)(x - xx), (float)(y - yy)));
                const int want = std::max((int)s[(size_t)y * W + x], (int)std::lround(std::clamp(3.0f - best, 0.0f, 1.0f) * 255));
                same = same && std::abs(want - (int)gs[(size_t)y * W + x]) <= 1;
            }
        CHECK(same);
        // Nothing inside: nothing grown; wrong sizes and radii give it back.
        const std::vector<std::uint8_t> empty((size_t)W * H, 0);
        CHECK(grow(empty, W, H, 5) == empty);
        CHECK(grow(cov, W + 1, H, 3) == cov && grow(cov, W, H, 0) == cov && grow(cov, W, H, std::nanf("")) == cov);
    }

    // Glow saved and read back; brand-linked; absent in JSON when untouched; nonsense clamped.
    Document d;
    Element e;
    e.id = "e1";
    e.kind = Kind::Text;
    e.glow = {true, 30, 2.5f, {10, 20, 30, 200}, "secondary"};
    d.elements.push_back(e);
    Element plain;
    plain.id = "e2";
    d.elements.push_back(plain);
    const std::string js = toJson(d);
    CHECK(js.find("\"glow\"") != std::string::npos && js.find("\"glow\"") == js.rfind("\"glow\""));   // only the one that has it
    const Document back = fromJson(js);
    CHECK(back.elements.size() == 2 && back.elements[0].glow == e.glow && back.elements[1].glow == Glow{});
    const Document bad = fromJson(R"({"elements":[{"id":"x","kind":"rect","glow":{"on":true,"size":9999,"strength":-3,"colour":"nope"}}]})");
    CHECK(bad.elements.size() == 1 && bad.elements[0].glow.on && bad.elements[0].glow.size == 120 && bad.elements[0].glow.strength == 0.25f &&
          bad.elements[0].glow.colour == Glow{}.colour);
    Brand br = defaultBrand();
    const Document applied = applyBrand(d, br);
    const Rgba second = brandColour(br, "secondary")->colour;
    CHECK(applied.elements[0].glow.colour == (Rgba{second.r, second.g, second.b, 200}));   // the kit's colour, its own alpha
    CHECK(unlinkBrand(d, br).elements[0].glow.brand.empty());
    Document off;
    Element o;
    o.id = "o";
    o.kind = Kind::Rect;
    o.fill = Fill::none();
    o.glow.colour = brandColour(br, "primary")->colour;   // matches the kit, but the glow is off
    off.elements.push_back(o);
    linkToBrand(off, br);
    CHECK(off.elements[0].glow.brand.empty());
}

static void testDsp() {
    std::printf("audio filters\n");
    namespace d = ncap::dsp;
    using namespace dsptest;
    auto db = [](float a, float b) { return d::linearToDb(a / b); };
    // Gain.
    {
        d::Filter f = d::Filter::make(d::Type::Gain);
        f.values["gain"] = 6;
        d::Processor p({f});
        auto v = sine(1000, 0.1f, 4800);
        run(p, v);
        CHECK(std::fabs(db(rms(v, 0, 4800), 0.1f / std::sqrt(2.0f)) - 6) < 0.05f);
    }
    // Noise gate: closes on quiet sound, opens on loud.
    {
        d::Processor p({d::Filter::make(d::Type::NoiseGate)});
        auto quiet = sine(500, 0.003f, 48000);   // about -50 dB
        run(p, quiet);
        CHECK(rms(quiet, 24000, 48000) < 0.0002f);
        auto loud = sine(500, 0.3f, 48000);
        run(p, loud);
        CHECK(std::fabs(db(rms(loud, 4800, 48000), 0.3f / std::sqrt(2.0f))) < 0.5f);
    }
    // Compressor: 12 dB over the threshold at 4:1 comes out about 9 dB lower.
    {
        d::Filter f = d::Filter::make(d::Type::Compressor);
        f.values["threshold"] = -24;
        f.values["ratio"] = 4;
        d::Processor p({f});
        auto v = sine(1000, d::dbToLinear(-12), 48000);
        run(p, v);
        const float outPeakDb = d::linearToDb(rms(v, 24000, 48000) * std::sqrt(2.0f));
        CHECK(outPeakDb < -19.5f && outPeakDb > -22.5f);
        CHECK(p.reductionDb() < -7);
        auto under = sine(1000, d::dbToLinear(-30), 48000);
        d::Processor p2({f});
        run(p2, under);
        CHECK(std::fabs(d::linearToDb(rms(under, 24000, 48000) * std::sqrt(2.0f)) + 30) < 0.3f);
    }
    // Expander: quieter below the threshold, untouched above.
    {
        d::Filter f = d::Filter::make(d::Type::Expander);
        f.values["threshold"] = -40;
        f.values["ratio"] = 2;
        d::Processor p({f});
        auto v = sine(800, d::dbToLinear(-50), 48000);
        run(p, v);
        const float out = d::linearToDb(rms(v, 24000, 48000) * std::sqrt(2.0f));
        CHECK(out < -56 && out > -64);
    }
    // Limiter: nothing ever over the ceiling, even a sudden full-scale burst.
    {
        d::Filter f = d::Filter::make(d::Type::Limiter);
        f.values["ceiling"] = -6;
        d::Processor p({f});
        auto v = sine(200, 0.05f, 9600);
        auto burst = sine(3000, 1.0f, 9600);
        v.insert(v.end(), burst.begin(), burst.end());
        run(p, v);
        float peak = 0;
        for (float x : v) peak = std::max(peak, std::fabs(x));
        CHECK(peak <= d::dbToLinear(-6) + 1e-5f);
        CHECK(p.latencyFrames() == 72);
    }
    // Equaliser: +6 dB low shelf lifts 50 Hz by about 6 dB, leaves 5 kHz alone.
    {
        d::Filter f = d::Filter::make(d::Type::Equaliser);
        f.values["low"] = 6;
        d::Processor p({f});
        auto lo = sine(50, 0.1f, 96000);
        run(p, lo);
        CHECK(std::fabs(db(rms(lo, 48000, 96000), 0.1f / std::sqrt(2.0f)) - 6) < 0.6f);
        d::Processor p2({f});
        auto hi = sine(5000, 0.1f, 48000);
        run(p2, hi);
        CHECK(std::fabs(db(rms(hi, 24000, 48000), 0.1f / std::sqrt(2.0f))) < 0.3f);
        d::Filter m = d::Filter::make(d::Type::Equaliser);
        m.values["mid"] = -12;
        m.values["midFreq"] = 1000;
        d::Processor p3({m});
        auto mid = sine(1000, 0.1f, 48000);
        run(p3, mid);
        CHECK(std::fabs(db(rms(mid, 24000, 48000), 0.1f / std::sqrt(2.0f)) + 12) < 0.6f);
    }
    // Balance: full left silences the right; centre changes nothing.
    {
        d::Filter f = d::Filter::make(d::Type::Balance);
        f.values["balance"] = -100;
        d::Processor p({f});
        auto v = sine(440, 0.5f, 4800);
        run(p, v);
        CHECK(rms(v, 0, 4800, 1) < 1e-4f && rms(v, 0, 4800, 0) > 0.3f);
        d::Processor p2({d::Filter::make(d::Type::Balance)});
        auto c = sine(440, 0.5f, 4800);
        run(p2, c);
        CHECK(std::fabs(rms(c, 0, 4800, 1) - rms(c, 0, 4800, 0)) < 1e-5f);
    }
    // Delay: an impulse comes out exactly the delay later.
    {
        d::Filter f = d::Filter::make(d::Type::Delay);
        f.values["delay"] = 10;   // 480 frames
        d::Processor p({f});
        std::vector<float> v(4800 * 2, 0.0f);
        v[0] = v[1] = 1;
        run(p, v);
        CHECK(v[480 * 2] == 1 && v[480 * 2 + 1] == 1 && v[0] == 0 && p.latencyFrames() == 480);
    }
    // Noise suppression: steady noise made much quieter; a tone in it kept (and nothing changed when there's no noise).
    {
        d::Processor p({d::Filter::make(d::Type::NoiseSuppression)});
        auto n = noise(0.05f, 48000 * 3);
        const float before = rms(n, 48000 * 2, 48000 * 3);
        run(p, n);
        const float after = rms(n, 48000 * 2, 48000 * 3);
        CHECK(db(after, before) < -10);
        d::Processor p2({d::Filter::make(d::Type::NoiseSuppression)});
        // Speech-like: a tone in bursts (0.25 s on, 0.25 s off) over steady noise. The bursts keep their level.
        auto mix = noise(0.02f, 48000 * 3, 7);
        auto tone = sine(1000, 0.3f, 48000 * 3);
        for (std::size_t i = 0; i < mix.size() / 2; ++i)
            if ((i / 12000) % 2 == 0) {
                mix[i * 2] += tone[i * 2];
                mix[i * 2 + 1] += tone[i * 2 + 1];
            }
        run(p2, mix);
        // The last burst (2.5 s to 2.75 s, shifted by the 512-frame latency), away from its edges.
        const std::size_t from = 120000 + 512 + 2400, to = 132000 + 512 - 2400;
        CHECK(std::fabs(db(rms(mix, from, to), 0.3f / std::sqrt(2.0f))) < 1.5f);
        // And between bursts, the noise is pushed down.
        CHECK(rms(mix, 132000 + 512 + 4800, 144000) < 0.02f / std::sqrt(3.0f) * 0.4f);
        CHECK(p2.latencyFrames() == 512);
    }
    // The chain as JSON: order, switches and values kept; junk dropped; values clamped.
    {
        d::Chain c = {d::Filter::make(d::Type::NoiseGate), d::Filter::make(d::Type::Compressor), d::Filter::make(d::Type::Limiter)};
        c[1].enabled = false;
        c[1].values["ratio"] = 8;
        const d::Chain r = d::fromJson(d::toJson(c));
        CHECK(r.size() == 3 && r[0].type == d::Type::NoiseGate && !r[1].enabled && r[1].get("ratio") == 8 && r[2].type == d::Type::Limiter);
        const d::Chain bad = d::fromJson(R"([{"type":"echo-chamber"},{"type":"gain","values":{"gain":99}},5])");
        CHECK(bad.size() == 1 && bad[0].get("gain") == 30);
        CHECK(d::describe(c[1]) == "Compressor: above -18 dB, 8.0:1");
        CHECK(d::Processor(c).latencyFrames() == 72);   // the disabled compressor isn't run
    }
}

static void testWritingCard() {
    std::printf("writing card\n");
    namespace dz = ncap::design;
    dz::Document d = dz::writingCardDesign("northray");
    CHECK(d.writing.on && d.writing.parts.size() == 8 && dz::usesTime(d));
    dz::Clock none;
    // Nothing from Writing Studio: nothing shows.
    CHECK(dz::buildWritingCard(d, {}, none).elements.empty());
    // A book and chapter: two parts, stacked, in a card that fits them.
    const std::vector<std::pair<std::string, std::string>> v = {{"book", "Dragonfall"}, {"chapter", "The Forge"}, {"status", "Draft"}};
    const dz::Document two = dz::buildWritingCard(d, v, none);
    auto named = [](const dz::Document& x, const std::string& n) -> const dz::Element* {
        for (auto& e : x.elements) if (e.name == n) return &e;
        return nullptr;
    };
    CHECK(named(two, "Book") && named(two, "Chapter") && !named(two, "Viewpoint") && !named(two, "Time left"));
    CHECK(named(two, "Card") && named(two, "Card")->h < 500 && named(two, "Chapter")->y > named(two, "Book")->y);
    // Switched off in the design, or live: gone, and the card shrinks.
    dz::Document noBook = d;
    noBook.writing.parts.erase(noBook.writing.parts.begin());
    const dz::Document one = dz::buildWritingCard(noBook, v, none);
    CHECK(!named(one, "Book") && named(one, "Chapter") && named(one, "Card")->h < named(two, "Card")->h);
    const dz::Document liveOff = dz::buildWritingCard(d, v, none, {"chapter"});
    CHECK(named(liveOff, "Book") && !named(liveOff, "Chapter"));
    // A sprint and a celebration appear in it while they last.
    dz::Clock sprint;
    sprint.sprintLeftMs = 120000;
    CHECK(named(dz::buildWritingCard(d, v, sprint), "Time left") && !named(dz::buildWritingCard(d, v, sprint), "Celebration words"));
    dz::Clock party;
    party.celebrateMs = 500;
    CHECK(named(dz::buildWritingCard(d, v, party), "Celebration words"));
    party.celebrateMs = dz::kCelebrationMs + 1;
    CHECK(!named(dz::buildWritingCard(d, v, party), "Celebration words"));
    // The cast: centred when it fits; scrolling, looping, clipped to the row when it doesn't.
    std::vector<std::pair<std::string, std::string>> cast = v;
    for (int i = 1; i <= 3; ++i) cast.push_back({"cast" + std::to_string(i), "C" + std::to_string(i)});
    CHECK(!dz::writingMoving(d, cast));
    for (int i = 4; i <= 12; ++i) cast.push_back({"cast" + std::to_string(i), "C" + std::to_string(i)});
    CHECK(dz::writingMoving(d, cast) && !dz::writingMoving(d, cast, {"cast"}));
    dz::Clock t0, t1;
    t1.elapsedMs = 1000;
    auto firstName = [&](const dz::Document& x) {
        for (auto& e : x.elements) if (e.name == "Cast name 1") return e.x;
        return -1e9f;
    };
    const dz::Document c0 = dz::buildWritingCard(d, cast, t0), c1 = dz::buildWritingCard(d, cast, t1);
    bool clipped = true;
    for (auto& e : c0.elements) if (e.name.rfind("Cast name", 0) == 0) clipped = clipped && e.clipW > 0;
    CHECK(clipped && std::fabs((firstName(c0) - firstName(c1)) - dz::kCastSpeed) < 0.5f);   // right to left, 40 px a second
    dz::Document ltr = d;
    ltr.writing.castRightToLeft = false;
    const float l0 = firstName(dz::buildWritingCard(ltr, cast, t0)), l1 = firstName(dz::buildWritingCard(ltr, cast, t1));
    CHECK(l1 > l0);
    // Laid out still (0.25.1): every character once from the row's left edge; slid by castOffset, the strip puts each
    // element where the whole card has it, at any time and in either direction (the graphics card's sums).
    for (const dz::Document* dd : {&d, &ltr}) {
        dz::Clock still;
        still.castStill = true;
        const dz::Document strip = dz::buildWritingCard(*dd, cast, still);
        CHECK(strip.cast.on && strip.cast.scrolling && strip.cast.period == 13 * dz::kCastSlot);
        int names = 0;
        for (auto& e : strip.elements) names += e.name.rfind("Cast name", 0) == 0;
        CHECK(names == 12 && std::fabs(firstName(strip) - strip.cast.x - 4) < 0.01f);
        for (double ms : {0.0, 777.0, 12345.0, 98765.0}) {
            dz::Clock at;
            at.elapsedMs = (std::int64_t)ms;
            const dz::Document whole = dz::buildWritingCard(*dd, cast, at);
            const float start = dz::castOffset(strip.cast, ms);
            CHECK(start <= strip.cast.x + 0.01f && start > strip.cast.x - strip.cast.period - 0.01f);
            bool all = true;
            for (auto& e : whole.elements) {
                if (e.clipW <= 0) continue;
                const dz::Element* same = named(strip, e.name);
                bool found = false;
                for (int k = -1; k <= 2 && same; ++k)
                    found = found || std::fabs(e.x - (same->x - strip.cast.x + start + k * strip.cast.period)) < 0.01f;
                all = all && found && same && same->y == e.y;
            }
            CHECK(all);
        }
    }
    CHECK(!dz::buildWritingCard(d, v, none).cast.on && !dz::buildWritingCard(d, cast, none, {"cast"}).cast.on);
    // Every theme's card splits (nothing is drawn over its cast row), with all of the row in the strip.
    for (auto& th : dz::builtInThemes()) {
        dz::Clock still;
        still.castStill = true;
        still.sprintLeftMs = 60000;
        const dz::Document built = dz::buildWritingCard(dz::writingCardDesign(th.id), cast, still);
        dz::Document base, strip;
        const bool split = dz::splitCastRow(built, base, strip);
        CHECK(split && base.elements.size() + strip.elements.size() == built.elements.size() && strip.width == (int)built.cast.period);
        if (!split) std::printf("  %s: something is drawn over the cast row\n", th.id.c_str());
        bool inside = true;
        for (auto& e : strip.elements) inside = inside && e.x >= 0 && e.x + e.w <= strip.width && e.clipW == 0;
        CHECK(inside);
    }
    // Saved and read back; and the old separate templates turned into it, keeping their page size.
    dz::Document back = dz::fromJson(dz::toJson(ltr));
    CHECK(back.writing == ltr.writing);
    dz::Document old;
    old.name = "Cast list (bookish)";
    old.width = 1200, old.height = 340;
    dz::Element e;
    e.kind = dz::Kind::Text;
    e.text = "{cast1}";
    dz::add(old, e);
    const dz::Document conv = dz::fromJson(dz::toJson(old));
    CHECK(conv.writing.on && conv.writing.look == "bookish" && conv.writing.parts == std::vector<std::string>{"cast"} && conv.width == 1200 && conv.height == 340);
    dz::Document mine = old;
    mine.name = "Cast list";
    mine.elements[0].text = "My own words";
    CHECK(!dz::fromJson(dz::toJson(mine)).writing.on);   // a design of the same name showing something else stays as it is
}


static void testThemes() {
    std::printf("themes\n");
    using namespace ncap::design;
    // Built in: six styles, seven themes, every style used.
    CHECK(themeStyles().size() == 8 && builtInThemes().size() == 9);
    for (auto& st : themeStyles()) {
        bool used = false;
        for (auto& t : builtInThemes()) used = used || t.style == st.key;
        CHECK(used);
    }
    CHECK(themeById({}, "aurora").id == "northray" && themeById({}, "nonsense").id == "northray" && themeById({}, "cosy").style == "cosy");
    CHECK(validThemeId("own-3") && !validThemeId("") && !validThemeId("Own") && !validThemeId("a/b") && !validThemeId(std::string(41, 'a')));
    // Your own: a copy with a new id, kept as JSON; built-in ids, unknown styles and repeats refused.
    std::vector<Theme> own;
    Theme a = copyTheme(themeById({}, "fantasy"), own);
    CHECK(a.id == "own-1" && !a.builtIn && a.style == "fantasy" && a.name == "Dark fantasy (mine)");
    a.accent = {10, 200, 30, 255};
    a.headingFont = "Cambria";
    a.corners = 1.6f;
    own.push_back(a);
    Theme b = copyTheme(themeById({}, "minimal"), own);
    CHECK(b.id == "own-2");
    own.push_back(b);
    const std::vector<Theme> back = themesFromJson(themesToJson(own));
    CHECK(back.size() == 2 && back[0] == own[0] && back[1] == own[1]);
    CHECK(themeById(own, "own-1").accent == (Rgba{10, 200, 30, 255}));
    CHECK(themesFromJson(R"({"themes":[{"id":"northray","style":"aurora"},{"id":"x1","style":"vapour"},{"id":"ok-1","style":"cosy"},{"id":"ok-1","style":"cosy"},{"id":"Bad","style":"cosy"}]})").size() == 1);
    CHECK(themesFromJson("nonsense").empty());
    {
        const Theme t = themesFromJson(R"({"themes":[{"id":"z","style":"scifi","accent":"#FF0000","corners":9}]})").front();
        CHECK(t.accent == (Rgba{255, 0, 0, 255}) && t.corners == 2.0f && t.panel == themeById({}, "scifi").panel && t.name == "z");
    }
    // The world colour: made readable on dark panels and on light ones.
    {
        const Theme dark = withWorldAccent(themeById({}, "fantasy"), {20, 10, 60, 255});
        const Theme light = withWorldAccent(themeById({}, "bookish"), {250, 240, 200, 255});
        auto lum = [](Rgba c) { return (0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b) / 255.0f; };
        CHECK(lum(dark.accent) >= 0.42f && lum(light.accent) <= 0.45f);
        Document d = themedTemplate("now-playing", themeById({}, "scifi"));
        recolourAccent(d, themeById({}, "scifi"), {255, 0, 0, 255});
        bool red = false, cyan = false;
        for (auto& e : d.elements) {
            const Rgba wa = withWorldAccent(themeById({}, "scifi"), {255, 0, 0, 255}).accent;
            red = red || (e.fill.type == Fill::Solid && e.fill.colour.r == wa.r && e.fill.colour.g == wa.g && e.fill.colour.b == wa.b);
            cyan = cyan || (e.fill.type == Fill::Solid && e.fill.colour.r == 0x22 && e.fill.colour.g == 0xE5);
        }
        CHECK(red && !cyan);
        // Stronger in 0.26: a deep colour keeps its richness (lightened, not mixed with white), edges and frames take it
        // too, and the strength blends from the theme's own towards it.
        auto chroma = [](Rgba c) { return (std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b})) / 255.0f; };
        const Rgba deep{90, 20, 120, 255};
        const Rgba rw = readableWorld(deep, true);
        CHECK(lum(rw) >= 0.42f && lum(rw) < 0.5f && chroma(rw) > 0.45f && rw.b > rw.g && rw.r > rw.g);
        const Rgba lightOnly = readableWorld(Rgba{250, 240, 200, 255}, false);
        CHECK(lum(lightOnly) <= 0.45f && lightOnly.r > lightOnly.b);
        const Theme bk = themeById({}, "bookish");
        const Theme full = withWorldAccent(bk, deep, 1), none = withWorldAccent(bk, deep, 0), mid = withWorldAccent(bk, deep);
        CHECK(full.accent.r == mid.accent.r && full.accent.g == mid.accent.g && full.accent.a == bk.accent.a);
        CHECK(!(none.accent == bk.accent) && none.edge == bk.edge && !(full.edge == bk.edge) && full.edge.a == bk.edge.a);
        Document framed = themedTemplate("starting-soon", bk);
        int edges = 0;
        for (auto& e : framed.elements) edges += e.stroke.r == bk.edge.r && e.stroke.g == bk.edge.g && e.stroke.b == bk.edge.b && e.strokeWidth > 0;
        recolourAccent(framed, bk, deep, 1);
        int moved = 0;
        for (auto& e : framed.elements) moved += e.stroke.r == full.edge.r && e.stroke.g == full.edge.g && e.stroke.b == full.edge.b && e.strokeWidth > 0;
        CHECK(edges > 0 && moved == edges);
    }
    // Every template in every theme: made, on its page, showing at least what NorthRay's shows, in the theme's fonts.
    auto shown = [](const Document& d) {
        Clock c;
        c.sprintLeftMs = 60000, c.celebrateMs = 100;
        std::vector<std::pair<std::string, std::string>> v = {{"book", "B"}, {"chapter", "C"}, {"today", "1"}, {"viewpoint", "V"}, {"cast1", "A"}, {"streamline", "s"}, {"placepic", "p.png"}};
        return buildWritingCard(d, v, c);
    };
    auto placeholders = [](const Document& d) {
        std::set<std::string> s;
        for (auto& e : d.elements)
            for (const std::string* t : {&e.text, &e.file})
                for (std::size_t i = t->find('{'); i != std::string::npos; i = t->find('{', i + 1)) {
                    const std::size_t j = t->find('}', i);
                    if (j != std::string::npos) s.insert(t->substr(i, j - i + 1));
                }
        return s;
    };
    for (auto& tt : themedTemplateList()) {
        const Document ref = shown(themedTemplate(tt.id, themeById({}, "northray")));
        CHECK(!ref.name.empty());
        for (auto& th : builtInThemes()) {
            const Document raw = themedTemplate(tt.id, th);
            CHECK(raw.templateId == tt.id && raw.theme == th.id && raw.followTheme);
            const Document d = shown(raw);
            const auto pa = placeholders(ref), pb = placeholders(d);
            CHECK(std::includes(pb.begin(), pb.end(), pa.begin(), pa.end()) && raw.width == themedTemplate(tt.id, builtInThemes()[0]).width);
            if (!std::includes(pb.begin(), pb.end(), pa.begin(), pa.end())) std::printf("  %s in %s misses details\n", tt.id, th.id.c_str());
            bool font = std::string(tt.id) == "logo-watermark" || th.id == "northray";
            for (auto& e : d.elements) {
                font = font || e.font == th.headingFont || e.font == th.bodyFont || e.font == th.labelFont;
                // Everything at least partly on the page (tape and corners may hang over its edge).
                const bool on = e.clipW > 0 || (e.x + e.w > 0 && e.y + e.h > 0 && e.x < d.width && e.y < d.height);
                CHECK(on);
                if (!on) std::printf("  off: %s %s %s %g %g %g %g\n", tt.id, th.id.c_str(), e.name.c_str(), e.x, e.y, e.w, e.h);
            }
            CHECK(font);
            if (!font) std::printf("  font: %s %s\n", tt.id, th.id.c_str());
            if (std::string(tt.id) == "facecam-frame") {
                const Element& f = raw.elements.front();
                CHECK(f.name == "Frame" && f.x == 20 && f.y == 20 && f.w == 640 && f.h == 360);
            }
        }
    }
    // Different designs, not just colours: the themes' Starting Soon screens have different elements.
    {
        std::set<std::set<std::string>> shapes;
        for (auto& st : themeStyles()) {
            std::set<std::string> names;
            for (auto& e : themedTemplate("starting-soon", themeById({}, st.key == std::string("aurora") ? "northray" : st.key)).elements) names.insert(e.name);
            shapes.insert(names);
        }
        CHECK(shapes.size() == themeStyles().size());
        bool portraitShapes[4] = {false, false, false, false};
        for (auto [id, mask, i] : {std::tuple{"northray", "circle", 0}, std::tuple{"bookish", "arch", 1}, std::tuple{"fantasy", "hexagon", 2}, std::tuple{"scifi", "hexagon", 3}})
            for (auto& e : shown(themedTemplate("writing", themeById({}, id))).elements) portraitShapes[i] = portraitShapes[i] || e.mask == mask;
        CHECK(portraitShapes[0] && portraitShapes[1] && portraitShapes[2] && portraitShapes[3]);
    }
    // Changing theme: made again in the new one, keeping words changed, what was hidden and what was added.
    {
        Document d = themedTemplate("starting-soon", themeById({}, "northray"));
        d.name = "My start";
        for (auto& e : d.elements) {
            if (e.name == "Title") e.text = "Almost time";
            if (e.name == "Subtitle") e.visible = false;
        }
        Element mine;
        mine.kind = Kind::Text, mine.name = "Mine", mine.text = "hello", mine.x = 10, mine.y = 10, mine.w = 200, mine.h = 50, mine.size = 20;
        add(d, mine);
        const Document f = retheme(d, themeById({}, "northray"), themeById({}, "fantasy"));
        CHECK(f.name == "My start" && f.theme == "fantasy" && f.templateId == "starting-soon" && f.followTheme);
        bool title = false, hidden = false, kept = false, ember = false;
        for (auto& e : f.elements) {
            title = title || (e.name == "Title" && e.text == "Almost time" && e.font == "Palatino Linotype");
            hidden = hidden || (e.name == "Subtitle" && !e.visible);
            kept = kept || (e.name == "Mine" && e.text == "hello" && e.font == "Palatino Linotype");
            ember = ember || e.name == "Ember";
        }
        CHECK(title && hidden && kept && ember);
        // And back: the same words, NorthRay's look again (its own design: no embers), and the added text kept once.
        const Document n = retheme(f, themeById({}, "fantasy"), themeById({}, "northray"));
        int mines = 0;
        bool t2 = false, emb = false;
        for (auto& e : n.elements) {
            mines += e.name == "Mine";
            t2 = t2 || (e.name == "Title" && e.text == "Almost time");
            emb = emb || e.name == "Ember";
        }
        CHECK(mines == 1 && t2 && !emb && n.theme == "northray");
        // A page made larger: the new design scaled to it.
        Document big = themedTemplate("lower-third", themeById({}, "northray"));
        big.width = 2000, big.height = 360;
        const Document bg = retheme(big, themeById({}, "northray"), themeById({}, "cosy"));
        CHECK(bg.width == 2000 && bg.height == 360);
        float right = 0;
        for (auto& e : bg.elements) right = std::max(right, e.x + e.w);
        CHECK(right > 1500);
        // A Writing card takes the theme; a hand-made design has its elements restyled.
        Document w = themedTemplate("writing", themeById({}, "bookish"));
        CHECK(retheme(w, themeById({}, "bookish"), themeById({}, "scifi")).writing.look == "scifi");
        Document plain;
        add(plain, mine);
        const Document pr = retheme(plain, themeById({}, "northray"), themeById({}, "cosy"));
        CHECK(pr.elements.front().font == "Candara" && pr.theme == "cosy");
    }
    // New elements in a theme's look.
    {
        Element p;
        p.kind = Kind::Image, p.file = "x.png";
        styleElement(p, themeById({}, "bookish"));
        CHECK(p.mask == "arch" && p.strokeWidth > 0);
        Element r;
        r.kind = Kind::Rect, r.w = 300, r.h = 100;
        styleElement(r, themeById({}, "minimal-light"));
        CHECK(r.fill.type == Fill::Solid && r.fill.colour.r == 255 && r.strokeWidth == 1);
    }
    // Designs from before themes: recognised by name and content, so they follow the theme from now on.
    {
        Document old = themedTemplate("lower-third", themeById({}, "bookish"));
        old.name = "Lower third (bookish)";
        old.templateId.clear(), old.theme.clear(), old.followTheme = false;
        const Document r = fromJson(toJson(old));
        CHECK(r.templateId == "lower-third" && r.theme == "bookish" && r.followTheme);
        Document other;
        other.name = "Lower third";
        add(other, Element{});
        const Document o = fromJson(toJson(other));
        CHECK(o.templateId.empty() && !o.followTheme);
        // Saved and read with its theme.
        const Document s = fromJson(toJson(themedTemplate("chat-box", themeById({}, "scifi"))));
        CHECK(s.templateId == "chat-box" && s.theme == "scifi" && s.followTheme);
    }
}

static void testSkyStyles() {
    std::printf("sky styles\n");
    namespace as = ncap::aurora_sky;
    CHECK(as::styles().size() == 8);
    as::Settings s;
    s.style = "scifi";
    s.colour3 = {255, 61, 203, 255};
    const as::Settings b = as::fromJson(as::toJson(s));
    CHECK(b.style == "scifi" && b.colour3 == s.colour3);
    CHECK(as::fromJson(R"({"style":"vapour"})").style == "aurora");
    float quiet[32], loudB[32];
    for (int i = 0; i < 32; ++i) quiet[i] = 0.02f, loudB[i] = 0.95f;
    const as::Pulse Q{quiet, 32, 0.05f}, L{loudB, 32, 0.9f};
    auto total = [&](const as::Settings& x, const as::Pulse* p, float secs) {
        float sum = 0;
        for (int yi = 0; yi < 24; ++yi)
            for (int xi = 0; xi < 32; ++xi) {
                const auto c = as::sample(x, (xi + 0.5f) / 32, (yi + 0.5f) / 24, secs, 1920, 1080, p);
                CHECK(c.r >= 0 && c.r <= 1 && c.g >= 0 && c.g <= 1 && c.b >= 0 && c.b <= 1);
                sum += c.r + c.g + c.b;
            }
        return sum;
    };
    as::Settings aur;
    const float aurora = total(aur, nullptr, 5);
    for (const std::string st : {"bookish", "fantasy", "scifi", "cosy", "minimal", "radio", "steampunk"}) {
        as::Settings x;
        x.style = st;
        x.night = {20, 16, 24, 255};
        const float sky = total(x, nullptr, 5);
        CHECK(std::fabs(sky - aurora) > 1);   // not the aurora's picture
        as::Settings wv = x;
        wv.wave = true;
        const float pq = total(x, &Q, 5), pl = total(x, &L, 5), wq = total(wv, &Q, 5), wl = total(wv, &L, 5);
        CHECK(pl > pq * 1.05f);   // loud music: more light
        CHECK(wl > wq * 1.02f || (st == "minimal" && std::fabs(wl - wq) > 1));
        CHECK(std::fabs(pl - wl) > 1 && std::fabs(sky - pl) > 1);   // sky, pulse and wave: three pictures
        if (!(pl > pq * 1.05f)) std::printf("  %s: pulse %g/%g wave %g/%g\n", st.c_str(), pq, pl, wq, wl);
        // Moving: a few seconds later it isn't the same.
        CHECK(std::fabs(total(x, nullptr, 5) - total(x, nullptr, 9)) > 0.001f || st == "minimal");
        // Every shader: nothing reserved, every value filled in, written out whole.
        for (bool p2 : {false, true})
            for (bool w2 : {false, true})
                for (bool stars : {false, true}) {
                    as::Settings z = x;
                    z.wave = w2, z.stars = stars;
                    const std::string src = as::shader(z, p2);
                    CHECK(hlslReservedWordIn(src).empty() && src.find('$') == std::string::npos && src.substr(src.size() - 2) == "}\n");
                    CHECK(src.find("atan2(") == std::string::npos);   // Wine's compiler has none
                    if (!hlslReservedWordIn(src).empty()) std::printf("  reserved: %s\n", hlslReservedWordIn(src).c_str());
                }
    }
    // Sci-fi's grid: lines below the horizon, a dark sky above it in between.
    {
        as::Settings x;
        x.style = "scifi";
        x.stars = false;
        float lo = 9, hi = 0;
        for (int i = 0; i < 400; ++i) {
            const auto c = as::sample(x, i / 400.0f, 0.85f, 1, 1920, 1080);
            lo = std::min(lo, c.g), hi = std::max(hi, c.g);
        }
        CHECK(hi > lo + 0.15f);
    }
    // Minimal's bars: the main colour at the middle of a loud bar, the background between bars.
    {
        as::Settings x;
        x.style = "minimal";
        x.colour1 = {255, 0, 0, 255};
        x.night = {0, 0, 0, 255};
        const auto on = as::sample(x, 12.5f / 40, 0.5f, 0, 1920, 1080, &L), off = as::sample(x, 12.98f / 40, 0.5f, 0, 1920, 1080, &L);
        CHECK(on.r > 0.9f && off.r < 0.2f);
    }
    // Bookish: gold dust only with sparkles on.
    {
        as::Settings x;
        x.style = "bookish";
        as::Settings y = x;
        y.stars = false;
        CHECK(total(x, nullptr, 3) > total(y, nullptr, 3));
    }
}

// ---------------------------------------------------------------- 0.29: backup to one file
static std::string slurp(const std::filesystem::path& p) {
    std::ifstream in(p.c_str(), std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}
static void spit(const std::filesystem::path& p, const std::string& text) {
    std::filesystem::create_directories(p.parent_path());
    std::ofstream out(p.c_str(), std::ios::binary | std::ios::trunc);
    out << text;
}

static void testBackup() {
    std::printf("backup\n");
    namespace fs = std::filesystem;
    using namespace ncap::backup;
    // Names a backup may hold, and ones it never may.
    CHECK(allowedEntry("Capture/settings.json"));
    CHECK(allowedEntry("Capture/scenes/Gaming.json"));
    CHECK(allowedEntry("Shared/brand.json"));
    CHECK(allowedEntry("Shared/profile.json"));
    CHECK(allowedEntry("Shared/Brand/fonts/Inter.ttf"));
    CHECK(allowedEntry("Library/files/pictures/cover.png"));
    CHECK(!allowedEntry("Capture/../evil.json"));
    CHECK(!allowedEntry("../Capture/settings.json"));
    CHECK(!allowedEntry("/etc/passwd"));
    CHECK(!allowedEntry("C:/Windows/x.json"));
    CHECK(!allowedEntry("Capture\\settings.json"));
    CHECK(!allowedEntry("Capture/plugins/tremolo.dll"));
    CHECK(!allowedEntry("Capture/plugins/notes.json"));
    CHECK(!allowedEntry("Capture/logs/capture-2026-12-24.log"));
    CHECK(!allowedEntry("Library/files/run.exe"));
    CHECK(!allowedEntry("Library/files/run.BAT"));
    CHECK(!allowedEntry("Shared/other.json"));
    CHECK(!allowedEntry("Capture/.hidden"));
    CHECK(!allowedEntry("Something/else.txt"));
    CHECK(!allowedEntry("Capture/Restore"));

    // Paths moved to another PC's folder, only where the whole folder matches.
    std::string t = R"({"file":"C:\\Users\\Sam\\AppData\\Local\\NorthRay\\Library\\files\\a.png","other":"C:\\Users\\Sam\\AppData\\Local\\NorthRayOld\\x"})";
    CHECK(relocatePaths(t, "C:\\Users\\Sam\\AppData\\Local\\NorthRay", "D:\\Profiles\\Alex\\AppData\\Local\\NorthRay\\") == 1);
    CHECK(t.find(R"(D:\\Profiles\\Alex\\AppData\\Local\\NorthRay\\Library\\files\\a.png)") != std::string::npos);
    CHECK(t.find(R"(NorthRayOld)") != std::string::npos);
    std::string u = R"({"a":"c:\\users\\sam\\appdata\\local\\northray\\Brand\\logo.png"})";
    CHECK(relocatePaths(u, "C:\\Users\\Sam\\AppData\\Local\\NorthRay", "E:\\N") == 1);
    CHECK(u == R"({"a":"E:\\N\\Brand\\logo.png"})");
    std::string same = "{}";
    CHECK(relocatePaths(same, "", "x") == 0);

    // A whole round trip between two "PCs".
    const fs::path root = fs::temp_directory_path() / "ncap-backup-test";
    fs::remove_all(root);
    Places a{root / "pcA" / "NorthRay" / "Capture", root / "pcA" / "NorthRay"};
    Places b{root / "pcB" / "NorthRay" / "Capture", root / "pcB" / "NorthRay"};
    std::string aFolder;
    { const auto s = a.northray.u8string(); aFolder.assign(s.begin(), s.end()); }
    std::string escaped;
    for (char c : aFolder) escaped += c == '\\' ? std::string("\\\\") : std::string(1, c);
    spit(a.capture / "settings.json", R"({"version":1,"sceneCollection":"Gaming"})");
    spit(a.capture / "scenes" / "Gaming.json", "{\"sources\":[{\"file\":\"" + escaped + "/Library/files/cover.png\"}]}");
    spit(a.capture / "profiles" / "Art.json", R"({"bitrate":6000})");
    spit(a.capture / "notes.txt", "Say hello");
    spit(a.capture / "logs" / "capture-2026-12-24.log", "log line");
    spit(a.capture / "plugins" / "tremolo.dll", "MZ");
    spit(a.northray / "brand.json", R"({"colours":["#112233"]})");
    spit(a.northray / "profile.json", R"({"twitch":"example"})");
    spit(a.northray / "Brand" / "logo.png", std::string("\x89PNG\r\n", 6));
    spit(a.northray / "Library" / "library.json", R"({"items":[]})");
    spit(a.northray / "Library" / "files" / "cover.png", std::string(5000, 'p'));

    const auto without = collect(a, false);
    bool hasLog = false, hasPlugin = false, hasLibrary = false, hasScene = false;
    for (const auto& e : without) {
        hasLog |= e.name.find("logs/") != std::string::npos;
        hasPlugin |= e.name.find(".dll") != std::string::npos;
        hasLibrary |= e.name.rfind("Library/", 0) == 0;
        hasScene |= e.name == "Capture/scenes/Gaming.json";
    }
    CHECK(!hasLog && !hasPlugin && !hasLibrary && hasScene);
    CHECK(without.size() == 7);
    CHECK(collect(a, true).size() == 9);
    CHECK(librarySize(a) == 5000 + 12);

    Options o;
    o.library = true;
    o.appVersion = "0.29.0";
    o.made = "2026-12-24 12:00";
    Manifest m;
    std::string err;
    const fs::path zip = root / "NorthRay Capture backup.zip";
    CHECK(make(a, zip, o, err, &m));
    CHECK(m.files == 9 && m.library && m.fromFolder == aFolder);
    CHECK(fs::exists(zip) && !fs::exists(zip.string() + ".part"));

    // PC B already has its own settings and a collection the backup doesn't hold.
    spit(b.capture / "settings.json", R"({"version":1,"sceneCollection":"Old"})");
    spit(b.capture / "scenes" / "Old.json", R"({"old":true})");
    spit(b.capture / "logs" / "keep.log", "B's log");
    Manifest got;
    CHECK(unpack(zip, b, got, err));
    CHECK(got.appVersion == "0.29.0" && got.library && got.files == 9);
    CHECK(pending(b));
    // Nothing is replaced until the next start.
    CHECK(slurp(b.capture / "settings.json").find("Old") != std::string::npos);
    fs::path kept;
    CHECK(applyPending(b, err, &kept, "2026-12-24 1200"));
    CHECK(!pending(b));
    CHECK(slurp(b.capture / "settings.json").find("Gaming") != std::string::npos);
    CHECK(fs::exists(b.capture / "profiles" / "Art.json"));
    CHECK(slurp(b.capture / "notes.txt") == "Say hello");
    CHECK(slurp(b.northray / "profile.json").find("example") != std::string::npos);
    CHECK(fs::exists(b.northray / "Brand" / "logo.png"));
    CHECK(fs::file_size(b.northray / "Library" / "files" / "cover.png") == 5000);
    CHECK(!fs::exists(b.capture / "plugins"));
    CHECK(slurp(b.capture / "logs" / "keep.log") == "B's log");   // logs are B's own, untouched
    // The scene's file path now points into B's NorthRay folder.
    std::string bFolder;
    { const auto s = b.northray.u8string(); bFolder.assign(s.begin(), s.end()); }
    std::string bEscaped;
    for (char c : bFolder) bEscaped += c == '\\' ? std::string("\\\\") : std::string(1, c);
    CHECK(slurp(b.capture / "scenes" / "Gaming.json").find(bEscaped + "/Library/files/cover.png") != std::string::npos);
    // What was replaced is kept.
    CHECK(kept.filename().string() == "Before restore 2026-12-24 1200");
    CHECK(slurp(kept / "Capture" / "settings.json").find("Old") != std::string::npos);
    CHECK(fs::exists(kept / "Capture" / "scenes" / "Old.json"));

    // Not a backup, a damaged one, and one from a newer version.
    spit(root / "nope.zip", "not a zip");
    CHECK(!unpack(root / "nope.zip", b, got, err) && err.find("isn't a NorthRay Capture backup") != std::string::npos);
    CHECK(!pending(b));
    {
        Places c{root / "pcC" / "NorthRay" / "Capture", root / "pcC" / "NorthRay"};
        spit(c.capture / "scenes" / "Bad.json", "{ this isn't json");
        CHECK(make(c, root / "bad.zip", o, err));
        CHECK(!unpack(root / "bad.zip", b, got, err) && err.find("Bad.json") != std::string::npos);
        CHECK(!pending(b));
    }
    // An empty Capture folder still makes a backup that restores to nothing in particular.
    {
        Places e{root / "pcE" / "NorthRay" / "Capture", root / "pcE" / "NorthRay"};
        fs::create_directories(e.capture);
        CHECK(make(e, root / "empty.zip", o, err, &m) && m.files == 0);
    }
    fs::remove_all(root);
}

// ---------------------------------------------------------------- 0.29: scenes from OBS
static const char* kObsCollection = R"OBS({
    "AuxAudioDevice1": {"id": "wasapi_input_capture", "versioned_id": "wasapi_input_capture", "name": "Mic/Aux", "uuid": "a1", "settings": {"device_id": "default"}, "mixers": 255, "volume": 0.8, "muted": false,
        "filters": [{"id": "noise_suppress_filter_v2", "name": "Noise Suppression", "enabled": true, "settings": {"suppress_level": -25}},
                    {"id": "compressor_filter", "name": "Compressor", "enabled": true, "settings": {"ratio": 4.0, "threshold": -20.0, "output_gain": 3.0}},
                    {"id": "vst_filter", "name": "Some VST", "enabled": true, "settings": {}}]},
    "DesktopAudioDevice1": {"id": "wasapi_output_capture", "name": "Desktop Audio", "uuid": "a2", "settings": {"device_id": "default"}, "mixers": 1, "volume": 1.0, "muted": true},
    "current_program_scene": "Just chatting",
    "current_scene": "Just chatting",
    "name": "Main streams",
    "scene_order": [{"name": "Gaming"}, {"name": "Just chatting"}, {"name": "BRB"}],
    "transitions": [{"id": "fade_transition", "name": "Fade"}],
    "groups": [
        {"id": "group", "name": "Facecam group", "uuid": "g1", "settings": {"items": [
            {"name": "Webcam", "source_uuid": "c1", "visible": true, "pos": {"x": 10.0, "y": 20.0}, "scale": {"x": 0.5, "y": 0.5}, "rot": 0.0, "align": 5, "bounds_type": 0, "bounds": {"x": 0, "y": 0}},
            {"name": "Frame", "source_uuid": "col1", "visible": true, "pos": {"x": 0.0, "y": 0.0}, "scale": {"x": 1.0, "y": 1.0}, "rot": 0.0, "align": 5, "bounds_type": 0, "bounds": {"x": 0, "y": 0}}
        ]}}
    ],
    "sources": [
        {"id": "scene", "name": "Gaming", "uuid": "s1", "settings": {"items": [
            {"name": "Game", "source_uuid": "w1", "visible": true, "locked": true, "pos": {"x": 0.0, "y": 0.0}, "scale": {"x": 1.0, "y": 1.0}, "rot": 0.0, "align": 5,
             "bounds_type": 2, "bounds_align": 0, "bounds": {"x": 1920.0, "y": 1080.0}, "crop_left": 0, "crop_top": 0, "crop_right": 0, "crop_bottom": 0},
            {"name": "Facecam group", "source_uuid": "g1", "visible": true, "pos": {"x": 1500.0, "y": 700.0}, "scale": {"x": 1.0, "y": 1.0}, "rot": 0.0, "align": 5, "bounds_type": 0, "bounds": {"x": 0, "y": 0}},
            {"name": "Logo", "source_uuid": "i1", "visible": false, "pos": {"x": 1880.0, "y": 40.0}, "scale": {"x": 0.25, "y": 0.25}, "rot": 0.0, "align": 6, "bounds_type": 0, "bounds": {"x": 0, "y": 0}},
            {"name": "Mic/Aux", "source_uuid": "a1", "visible": true, "pos": {"x": 0, "y": 0}, "scale": {"x": 1, "y": 1}, "align": 5}
        ]}},
        {"id": "scene", "name": "Just chatting", "uuid": "s2", "settings": {"items": [
            {"name": "Background", "source_uuid": "col2", "visible": true, "pos": {"x": 0.0, "y": 0.0}, "scale": {"x": 1.0, "y": 1.0}, "rot": 0.0, "align": 5, "bounds_type": 0, "bounds": {"x": 0, "y": 0}},
            {"name": "Webcam", "source_uuid": "c1", "visible": true, "pos": {"x": 960.0, "y": 540.0}, "scale": {"x": 1.0, "y": 1.0}, "rot": 90.0, "align": 0,
             "bounds_type": 0, "bounds": {"x": 0, "y": 0}, "crop_left": 100, "crop_right": 100},
            {"name": "Title", "source_uuid": "t1", "visible": true, "pos": {"x": 100.0, "y": 900.0}, "scale": {"x": 1.0, "y": 1.0}, "rot": 0.0, "align": 5, "bounds_type": 0, "bounds": {"x": 0, "y": 0}},
            {"name": "Gaming", "source_uuid": "s1", "visible": true, "pos": {"x": 1280.0, "y": 0.0}, "scale": {"x": 0.3333, "y": 0.3333}, "rot": 0.0, "align": 5, "bounds_type": 0, "bounds": {"x": 0, "y": 0}},
            {"name": "Chat widget", "source_uuid": "b1", "visible": true, "pos": {"x": 1520.0, "y": 300.0}, "scale": {"x": 1.0, "y": 1.0}, "rot": 0.0, "align": 5, "bounds_type": 0, "bounds": {"x": 0, "y": 0}},
            {"name": "Mystery", "source_uuid": "x1", "visible": true, "pos": {"x": 0, "y": 0}, "scale": {"x": 1, "y": 1}, "align": 5}
        ]}},
        {"id": "scene", "name": "BRB", "uuid": "s3", "settings": {"items": [
            {"name": "Break slides", "source_uuid": "sl1", "visible": true, "pos": {"x": 0, "y": 0}, "scale": {"x": 1, "y": 1}, "align": 5},
            {"name": "Break music", "source_uuid": "m1", "visible": true, "pos": {"x": 0, "y": 0}, "scale": {"x": 1, "y": 1}, "align": 5}
        ]}},
        {"id": "game_capture", "name": "Game", "uuid": "w1", "settings": {"capture_mode": "window", "window": "My Game#3A Remastered:UnityWndClass:mygame.exe"}},
        {"id": "dshow_input", "name": "Webcam", "uuid": "c1", "settings": {"video_device_id": "HD Webcam:\\\\?\\usb#vid_1234&pid_5678#0001#{65e8773d-8f56-11d0-a3b9-00a0c9223196}\\global", "res_type": 1, "resolution": "1280x720"},
         "filters": [{"id": "color_filter_v2", "name": "Color Correction", "enabled": true, "settings": {"brightness": 0.1, "contrast": 0.2, "saturation": 0.3, "gamma": -0.5}},
                     {"id": "chroma_key_filter_v2", "name": "Chroma Key", "enabled": true, "settings": {"key_color_type": "green", "similarity": 420, "smoothness": 60}}]},
        {"id": "image_source", "name": "Logo", "uuid": "i1", "settings": {"file": "C:/Users/Sam/Pictures/logo.png"}},
        {"id": "color_source_v3", "name": "Background", "uuid": "col2", "settings": {"color": 4280295456, "width": 1920, "height": 1080}},
        {"id": "color_source_v3", "name": "Frame", "uuid": "col1", "settings": {"color": 2164195328, "width": 400, "height": 300}},
        {"id": "text_gdiplus_v3", "name": "Title", "uuid": "t1", "settings": {"text": "Talking about books", "font": {"face": "Georgia", "size": 72, "flags": 1}, "color": 4278255615, "outline": true, "outline_size": 3, "outline_color": 4278190080}},
        {"id": "browser_source", "name": "Chat widget", "uuid": "b1", "settings": {"url": "https://example.com/chat", "width": 380, "height": 600, "reroute_audio": true, "fps_custom": true, "fps": 60}},
        {"id": "browser_source", "name": "Local clock", "uuid": "b2", "settings": {"is_local_file": true, "local_file": "C:/Overlays/my clock.html", "css": "body{}"}},
        {"id": "browser_source", "name": "Odd page", "uuid": "b3", "settings": {"url": "javascript:alert(1)"}},
        {"id": "slideshow", "name": "Break slides", "uuid": "sl1", "settings": {"files": [{"value": "C:/Users/Sam/Pictures/Breaks/one.png"}, {"value": "C:/Users/Sam/Pictures/Breaks/two.png"}], "slide_time": 5000}},
        {"id": "ffmpeg_source", "name": "Break music", "uuid": "m1", "settings": {"local_file": "C:/Users/Sam/Music/break.mp3", "looping": true, "is_local_file": true}, "volume": 0.5, "mixers": 3},
        {"id": "some_plugin_source", "name": "Mystery", "uuid": "x1", "settings": {}},
        {"id": "wasapi_process_output_capture", "name": "Discord", "uuid": "p1", "settings": {"window": "Discord:Chrome_WidgetWin_1:Discord.exe"}, "volume": 0.6}
    ]
}
)OBS";

static bool nearly(float a, float b, float tol = 0.6f) { return std::fabs(a - b) <= tol; }

static void testObsPlacement() {
    std::printf("obs placement\n");
    using namespace ncap::obs;
    // Plain: top-left alignment, scale 0.5 of a 1280x720 camera.
    Placement p;
    p.posX = 100, p.posY = 50, p.scaleX = 0.5f, p.scaleY = 0.5f;
    Transform t = place(p, 1280, 720);
    CHECK(nearly(t.x, 100) && nearly(t.y, 50) && nearly(t.width, 640) && nearly(t.height, 360) && t.rotation == 0);
    // Aligned by its top-right corner (align = right | top).
    p.align = 2 | 4;
    t = place(p, 1280, 720);
    CHECK(nearly(t.x, 100 - 640) && nearly(t.y, 50));
    // Centred (align 0), turned 90 degrees about its centre: the centre stays put.
    p.align = 0;
    p.rotation = 90;
    t = place(p, 1280, 720);
    CHECK(nearly(t.x + t.width / 2, 100) && nearly(t.y + t.height / 2, 50) && nearly(t.rotation, 90));
    // Top-left alignment turned 90: OBS turns about the corner, so the centre moves.
    p.align = 5;
    t = place(p, 1280, 720);
    // The box (640x360) from the corner, turned 90 clockwise: its centre at corner + (-180, 320).
    CHECK(nearly(t.x + t.width / 2, 100 - 180) && nearly(t.y + t.height / 2, 50 + 320));
    // Bounds: scale to inner bounds, a 4:3 source in a 16:9 box, centred inside it.
    Placement b;
    b.boundsType = 2;
    b.boundsX = 1920, b.boundsY = 1080;
    b.boundsAlign = 0;
    t = place(b, 1024, 768);
    CHECK(nearly(t.height, 1080) && nearly(t.width, 1440) && nearly(t.x, 240) && nearly(t.y, 0));
    // Stretch needs no size at all.
    b.boundsType = 1;
    CHECK(!needsSourceSize(b));
    t = place(b, 1024, 768);
    CHECK(nearly(t.width, 1920) && nearly(t.height, 1080) && nearly(t.x, 0));
    // Scale outer: fills the box (cut off is OBS's own business).
    b.boundsType = 3;
    t = place(b, 1024, 768);
    CHECK(nearly(t.width, 1920) && nearly(t.height, 1440) && nearly(t.y, -180));
    // Crop: the size is the cropped picture's.
    Placement c;
    c.cropLeft = 100, c.cropRight = 100;
    t = place(c, 1280, 720);
    CHECK(nearly(t.width, 1080) && t.cropLeft == 100 && t.cropRight == 100);
    // A negative scale mirrors it.
    Placement f;
    f.posX = 500;
    f.scaleX = -1;
    t = place(f, 200, 100);
    CHECK(t.flipH && !t.flipV && nearly(t.width, 200) && nearly(t.x, 300));
    // A smaller Capture canvas scales everything.
    Placement s;
    s.posX = 1920, s.posY = 1080, s.align = 2 | 8, s.canvasScaleX = s.canvasScaleY = 1280.0f / 1920.0f;
    t = place(s, 1920, 1080);
    CHECK(nearly(t.x, 0) && nearly(t.y, 0) && nearly(t.width, 1280) && nearly(t.height, 720));

    const WindowRef w = parseWindow("My Game#3A Remastered:UnityWndClass:mygame.exe");
    CHECK(w.title == "My Game: Remastered" && w.windowClass == "UnityWndClass" && w.exe == "mygame.exe");
    CHECK(parseWindow("Only a title").title == "Only a title");
    CHECK(colourFromObs(0xFF0000FFu) == "#FF0000");
    CHECK(colourFromObs(0x8000FF00u) == "#00FF0080");
    int cw = 0, ch = 0;
    CHECK(canvasFromProfile("[General]\nName=Untitled\n\n[Video]\r\nBaseCX=2560\r\nBaseCY=1440\r\nOutputCX=1920\n", cw, ch) && cw == 2560 && ch == 1440);
    CHECK(!canvasFromProfile("[Output]\nBaseCX=1\n", cw, ch));
}

static void testObsImport() {
    std::printf("obs import\n");
    using namespace ncap::obs;
    SceneCollection c;
    const size_t scenesBefore = c.scenes().size();
    Resolver r;
    r.monitor = [](int, const std::string&, float& w, float& h) { w = 1920, h = 1080; return std::string("\\\\.\\DISPLAY1"); };
    r.camera = [](const std::string& name, const std::string&) { return name == "HD Webcam" ? std::string("cam-link-1") : std::string(); };
    r.pictureSize = [](const std::string& file, float& w, float& h) {
        if (file.find("logo.png") == std::string::npos) return false;
        w = 400, h = 400;
        return true;
    };
    Options o;
    Result res;
    std::string err;
    CHECK(importCollection(kObsCollection, c, r, o, res, err));
    CHECK(res.collectionName == "Main streams");
    CHECK(res.scenes.size() == 3);
    // The three scenes, in OBS's order, plus the group's own scene.
    CHECK(c.scenes().size() == scenesBefore + 4);
    const Scene* gaming = c.scene(res.scenes[0]);
    const Scene* chatting = c.scene(res.scenes[1]);
    const Scene* brb = c.scene(res.scenes[2]);
    CHECK(gaming && gaming->name == "Gaming" && chatting && chatting->name == "Just chatting" && brb && brb->name == "BRB");
    CHECK(res.currentScene == res.scenes[1]);
    auto sourceNamed = [&](const std::string& n) -> const Source* {
        for (auto& s : c.sources()) if (s.name == n) return &s;
        return nullptr;
    };
    auto settings = [](const Source* s) { return nlohmann::json::parse(s->settings); };
    // Gaming: the game's window (locked, filling the canvas), the facecam group, the hidden logo; the mic isn't an item.
    CHECK(gaming->items.size() == 3);
    const Source* game = sourceNamed("Game");
    CHECK(game && game->kind == SourceKind::Window);
    CHECK(settings(game)["title"] == "My Game: Remastered" && settings(game)["exe"] == "mygame.exe");
    CHECK(gaming->items[0].locked && gaming->items[0].visible);
    // A window's size isn't known until it runs: waiting to be placed exactly.
    bool gamePending = false;
    for (auto& p : res.pending) gamePending |= p.item == gaming->items[0].id && p.placement.boundsType == 2;
    CHECK(gamePending);
    // The group: a scene in the Groups folder holding the webcam and frame, placed in the group's space.
    CHECK(c.isGroupItem(gaming->id, gaming->items[1].id));
    const Scene* group = c.scene(SceneCollection::nestedScene(*c.source(gaming->items[1].source)));
    CHECK(group && group->name == "Facecam group" && group->folder == "Groups" && group->items.size() == 2);
    if (group && group->items.size() == 2) {
        const Transform& cam = group->items[0].transform;
        CHECK(nearly(cam.x, 1510) && nearly(cam.y, 720) && nearly(cam.width, 640) && nearly(cam.height, 360));
        const Transform& frame = group->items[1].transform;
        CHECK(nearly(frame.x, 1500) && nearly(frame.y, 700) && nearly(frame.width, 400) && nearly(frame.height, 300));
    }
    // The logo: hidden, a quarter of 400 px, aligned by its top-right corner.
    const SceneItem& logo = gaming->items[2];
    CHECK(!logo.visible && nearly(logo.transform.width, 100) && nearly(logo.transform.x, 1780) && nearly(logo.transform.y, 40));
    // The webcam: shared between scenes, found by name, with its colour correction and its key.
    const Source* cam = sourceNamed("Webcam");
    CHECK(cam && cam->kind == SourceKind::Camera && settings(cam)["device"] == "cam-link-1");
    const grade::Grade g = grade::fromJson(settings(cam)["grade"].dump());
    CHECK(g.on && nearly(g.brightness, 10, 0.01f) && nearly(g.contrast, 10, 0.01f) && nearly(g.saturation, 15, 0.01f) && g.gamma > 0);
    int camItems = 0;
    for (auto& sc : c.scenes())
        for (auto& it : sc.items)
            if (it.source == cam->id) {
                ++camItems;
                CHECK(it.key.on && nearly(it.key.similarity, 42, 0.01f));
            }
    CHECK(camItems == 2);
    // Just chatting: the turned, cropped webcam centred on the canvas.
    CHECK(chatting->items.size() == 5);   // the unknown plug-in source left out
    const Transform& turned = chatting->items[1].transform;
    CHECK(nearly(turned.width, 1080) && nearly(turned.height, 720) && nearly(turned.rotation, 90));
    CHECK(nearly(turned.x + turned.width / 2, 960) && nearly(turned.y + turned.height / 2, 540));
    // Text, colour, web page and the nested Gaming scene.
    const Source* title = sourceNamed("Title");
    CHECK(title && title->kind == SourceKind::Text && settings(title)["text"] == "Talking about books" && settings(title)["font"] == "Georgia" &&
          settings(title)["bold"] == true && settings(title)["colour"] == "#FFFF00" && settings(title)["outline"] == 3);
    const Source* bg = sourceNamed("Background");
    CHECK(bg && bg->kind == SourceKind::Colour && settings(bg)["colour"] == "#202020");
    const Source* web = sourceNamed("Chat widget");
    CHECK(web && web->kind == SourceKind::Browser && settings(web)["url"] == "https://example.com/chat");
    CHECK(web && settings(web)["sound"] == "mixer" && settings(web)["fps"] == 60 && settings(web)["width"] == 380 &&
          settings(web)["css"] == ::ncap::web::kDefaultCss);   // OBS's empty style: the see-through one
    if (const Source* clock = sourceNamed("Local clock"))
        CHECK(settings(clock)["url"] == "file:///C:/Overlays/my%20clock.html" && settings(clock)["css"] == "body{}");
    CHECK(c.source(chatting->items[3].source)->kind == SourceKind::Scene);
    CHECK(nearly(chatting->items[3].transform.width, 640, 1) && nearly(chatting->items[3].transform.x, 1280));
    // BRB: the slideshow's folder, the music with its volume and tracks.
    const Source* slides = sourceNamed("Break slides");
    CHECK(slides && settings(slides)["folder"] == "C:\\Users\\Sam\\Pictures\\Breaks" && settings(slides)["seconds"] == 5);
    const Source* music = sourceNamed("Break music");
    CHECK(music && music->kind == SourceKind::Media && settings(music)["files"][0] == "C:\\Users\\Sam\\Music\\break.mp3" &&
          nearly(settings(music)["volume"].get<float>(), 0.5f, 0.001f) &&
          settings(music)["buses"].get<unsigned>() == (routing::Stream | routing::Track1 | routing::Track2));
    // Sound: the mic (with its filters, the VST left out), desktop audio (muted) and Discord's sound, once each.
    const Source* mic = sourceNamed("Mic/Aux");
    CHECK(mic && mic->kind == SourceKind::InputAudio && settings(mic)["device"] == "default");
    const dsp::Chain chain = dsp::fromJson(settings(mic)["filters"].dump());
    CHECK(chain.size() == 2 && chain[0].type == dsp::Type::NoiseSuppression && chain[1].type == dsp::Type::Compressor &&
          nearly(chain[1].get("ratio"), 4, 0.01f) && nearly(chain[1].get("makeup"), 3, 0.01f));
    const Source* desk = sourceNamed("Desktop Audio");
    CHECK(desk && desk->kind == SourceKind::DesktopAudio && settings(desk)["muted"] == true);
    const Source* discord = sourceNamed("Discord");
    CHECK(discord && discord->kind == SourceKind::ApplicationAudio && settings(discord)["exe"] == "Discord.exe");
    int mics = 0;
    for (auto& s : c.sources()) mics += s.name.rfind("Mic/Aux", 0) == 0;
    CHECK(mics == 1);
    // What didn't come across is said.
    auto noted = [&](const char* words) {
        for (auto& n : res.notes) if (n.find(words) != std::string::npos) return true;
        return false;
    };
    CHECK(noted("Mystery") && noted("Some VST") && noted("transitions") && noted("Game captures"));
    CHECK(!sourceNamed("Odd page") || noted("Odd page"));
    // It survives a save and load.
    SceneCollection again;
    CHECK(again.fromJson(c.toJson()) && again.scenes().size() == c.scenes().size());

    // Importing twice: names that clash get a number; and to a smaller canvas, everything scales.
    SceneCollection small;
    small.canvasWidth = 1280, small.canvasHeight = 720;
    Options o2;
    o2.obsCanvasW = 1920, o2.obsCanvasH = 1080;
    Result r2;
    CHECK(importCollection(kObsCollection, small, r, o2, r2, err));
    const Scene* chat2 = small.scene(r2.scenes[1]);
    CHECK(chat2 && nearly(chat2->items[1].transform.x + chat2->items[1].transform.width / 2, 640));
    CHECK(noted("Mystery") && r2.notes[0].find("scaled") != std::string::npos);
    Result r3;
    CHECK(importCollection(kObsCollection, small, r, o2, r3, err));
    CHECK(small.scene(r3.scenes[0])->name == "Gaming 2");

    // Not an OBS collection: nothing changes.
    SceneCollection untouched;
    const std::string before = untouched.toJson();
    Result r4;
    CHECK(!importCollection("{\"hello\":1}", untouched, r, o, r4, err) && untouched.toJson() == before);
    CHECK(!importCollection("not json", untouched, r, o, r4, err));
    CHECK(!importCollection("{\"sources\":[]}", untouched, r, o, r4, err) && err.find("no scenes") != std::string::npos);
}

static void testGrade() {
    std::printf("colour correction\n");
    using namespace ncap::grade;
    Grade g;
    CHECK(g.neutral());
    Params p = params(g);
    float r = 0.3f, gg = 0.5f, b = 0.7f;
    apply(p, r, gg, b);
    CHECK(nearly(r, 0.3f, 1e-5f) && nearly(gg, 0.5f, 1e-5f) && nearly(b, 0.7f, 1e-5f));
    g.on = true;
    CHECK(g.neutral());   // on, but nothing moved
    // Brightness lifts everything; contrast spreads about mid-grey; mid-grey stays put under contrast.
    g.brightness = 50;
    p = params(g);
    r = gg = b = 0.2f;
    apply(p, r, gg, b);
    CHECK(r > 0.35f && nearly(r, gg, 1e-5f) && nearly(gg, b, 1e-5f));
    g = Grade{};
    g.on = true;
    g.contrast = 60;
    p = params(g);
    float m = 0.5f, m2 = 0.5f, m3 = 0.5f;
    apply(p, m, m2, m3);
    CHECK(nearly(m, 0.5f, 1e-4f));
    float lo = 0.3f, lo2 = 0.3f, lo3 = 0.3f;
    apply(p, lo, lo2, lo3);
    CHECK(lo < 0.3f);
    // Saturation -100 is grey; warmth moves red up and blue down.
    g = Grade{};
    g.on = true;
    g.saturation = -100;
    p = params(g);
    r = 0.9f, gg = 0.2f, b = 0.1f;
    apply(p, r, gg, b);
    CHECK(nearly(r, gg, 1e-4f) && nearly(gg, b, 1e-4f));
    g = Grade{};
    g.on = true;
    g.warmth = 100;
    p = params(g);
    r = gg = b = 0.5f;
    apply(p, r, gg, b);
    CHECK(r > 0.5f && b < 0.5f && nearly(gg, 0.5f, 0.02f));
    // Gamma lightens mid-tones but keeps black and white.
    g = Grade{};
    g.on = true;
    g.gamma = 100;
    p = params(g);
    float k0 = 0, k1 = 0, k2 = 0, w0 = 1, w1 = 1, w2 = 1, h0 = 0.25f, h1 = 0.25f, h2 = 0.25f;
    apply(p, k0, k1, k2);
    apply(p, w0, w1, w2);
    apply(p, h0, h1, h2);
    CHECK(nearly(k0, 0, 1e-5f) && nearly(w0, 1, 1e-5f) && nearly(h0, 0.5f, 1e-4f));
    // Looks: black and white is grey; amount 0 is no look; output is always 0..1.
    g = Grade{};
    g.on = true;
    g.look = Look::Mono;
    p = params(g);
    r = 1, gg = 0, b = 0;
    apply(p, r, gg, b);
    CHECK(nearly(r, 0.2126f, 1e-4f) && nearly(gg, r, 1e-5f));
    g.lookAmount = 0;
    CHECK(g.neutral());
    for (int l = 0; l < kLooks; ++l) {
        Grade x;
        x.on = true;
        x.look = (Look)l;
        x.brightness = 100, x.contrast = 100, x.saturation = 100;
        const Params q = params(x);
        for (float v : {0.0f, 0.5f, 1.0f}) {
            float a = v, bb = 1 - v, cc = v * 0.5f;
            apply(q, a, bb, cc);
            CHECK(a >= 0 && a <= 1 && bb >= 0 && bb <= 1 && cc >= 0 && cc <= 1);
        }
        CHECK(lookFromKey(lookKey((Look)l)) == (Look)l);
    }
    // JSON round trip, clamping and junk.
    Grade j;
    j.on = true, j.brightness = 12, j.look = Look::Film, j.lookAmount = 40;
    CHECK(fromJson(toJson(j)) == j);
    const Grade wild = fromJson(R"({"on":true,"brightness":900,"contrast":"lots","look":"glitter"})");
    CHECK(wild.on && wild.brightness == 100 && wild.contrast == 0 && wild.look == Look::None);
    CHECK(!fromJson("nonsense").on);
    CHECK(presets().size() >= 6);
    for (auto& pr : presets()) CHECK(pr.grade.on && !pr.grade.neutral());
}

// ---------------------------------------------------------------- replay buffer (0.30)

static void testReplay() {
    using namespace ncap;
    CHECK(replay::lengthText(30) == "30 s");
    CHECK(replay::lengthText(60) == "1 min");
    CHECK(replay::lengthText(150) == "2 min 30 s");
    CHECK(replay::clampLength(1) == 5 && replay::clampLength(9999) == 600);
    CHECK(replay::memoryEstimate(12000, 1, 160, 30) == (12000ull + 160) * 1000 / 8 * 32);
    // 30 fps video with a keyframe every 2 s, one audio track at ~47 packets a second; 20 s pushed.
    const media::Bytes key = {0, 0, 0, 1, 0x67, 0x64, 0x00, 0x28, 0xAC, 0, 0, 0, 1, 0x68, 0xEE, 0x3C, 0x80, 0, 0, 0, 1, 0x65, 0x88, 0x84};
    const media::Bytes delta = {0, 0, 0, 1, 0x41, 0x9A, 0x02};
    auto feed = [&](replay::Buffer& b, double fromS, double toS) {
        std::int64_t v = (std::int64_t)(fromS * 30), a = (std::int64_t)(fromS * 48000 / 1024);
        for (;;) {
            const std::int64_t vt = v * 1000000 / 30, at = a * 1024 * 1000000 / 48000;
            if (vt >= toS * 1e6 && at >= toS * 1e6) break;
            media::Packet p;
            if (vt <= at) {
                p.stream = 0;
                p.pts = p.dts = vt;
                p.keyframe = v % 60 == 0;
                p.data = p.keyframe ? key : delta;
                ++v;
            } else {
                p.stream = 1;
                p.pts = p.dts = at;
                p.data = {0x21, 0x10, 0x04};
                ++a;
            }
            b.push(std::move(p));
        }
    };
    replay::Buffer b(5);
    CHECK(b.clip().packets.empty());
    feed(b, 0, 20);
    // It keeps at least 5 s, from a keyframe, and no more than one keyframe interval extra.
    CHECK(b.seconds() >= 5.0 - 0.05 && b.seconds() <= 7.0 + 0.05);
    auto c = b.clip();
    CHECK(!c.packets.empty());
    CHECK(c.packets.front().stream == 0 && c.packets.front().keyframe && c.packets.front().pts == 0);
    bool audioBefore = false, sawAudio = false;
    std::int64_t lastV = -1;
    bool videoOrdered = true;
    for (auto& p : c.packets) {
        if (p.stream == 1) {
            sawAudio = true;
            if (p.pts < 0) audioBefore = true;
        } else {
            if (p.pts < lastV) videoOrdered = false;
            lastV = p.pts;
        }
    }
    CHECK(sawAudio && !audioBefore && videoOrdered);
    CHECK(std::fabs(c.seconds - b.seconds()) < 1e-9);
    // Longer: nothing is dropped until there's enough.
    b.setLength(15);
    feed(b, 20, 24);
    CHECK(b.seconds() >= 9.0);   // it only had ~7 s; it grows again from here
    // The memory cap wins over the length, from a later keyframe.
    replay::Buffer small(600, 2000);
    feed(small, 0, 20);
    CHECK(small.bytes() <= 2000 + 2000);
    CHECK(small.clip().packets.empty() || small.clip().packets.front().keyframe);
    // Writing a clip gives a Matroska file that starts with the EBML magic.
    mkv::MemorySink sink;
    std::string err;
    std::vector<mkv::AudioTrack> at = {{"Track 1", 48000, 2, media::aacConfig(48000, 2)}};
    CHECK(replay::writeClip(c, sink, 1920, 1080, 30, at, err));
    CHECK(sink.bytes.size() > 100 && sink.bytes[0] == 0x1A && sink.bytes[1] == 0x45 && sink.bytes[2] == 0xDF && sink.bytes[3] == 0xA3);
    replay::Buffer::Clip none;
    mkv::MemorySink s2;
    CHECK(!replay::writeClip(none, s2, 1920, 1080, 30, at, err) && !err.empty());
    // Before any keyframe and with no keyframe ever, the cap still holds.
    replay::Buffer nokey(30, 100);
    for (int i = 0; i < 100; ++i) {
        media::Packet p;
        p.stream = 0;
        p.pts = p.dts = i * 33333;
        p.data = delta;
        nokey.push(std::move(p));
    }
    CHECK(nokey.bytes() <= 100 && nokey.clip().packets.empty());
}

// ---------------------------------------------------------------- drawing on the stream (0.30)

// Background blur and auto-framing (0.33): the person model, its input, the settings and the framing maths.
static void testSegment() {
    using namespace ncap::segment;
    using SBox = ncap::segment::Box;
    std::size_t size = 0;
    const std::uint8_t* bytes = bundledModel(size);
    CHECK(bytes && size > 100000);
    Network net;
    std::string err;
    CHECK(net.load(bytes, size, err));
    CHECK(err.empty() && net.inputWidth() == 256 && net.inputHeight() == 144);
    // The same head-and-shoulders figure the exporter checks against TensorFlow Lite (tools/capture/export-segmenter.py).
    const int H = 144, W = 256;
    std::vector<float> img((std::size_t)W * H * 3, 0.35f);
    std::vector<bool> fig((std::size_t)W * H, false);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const float fx = (float)x, fy = (float)y;
            const bool head = (fx - W / 2.0f) * (fx - W / 2.0f) / ((W * 0.09f) * (W * 0.09f)) + (fy - H * 0.38f) * (fy - H * 0.38f) / ((H * 0.2f) * (H * 0.2f)) < 1;
            const bool body = (fx - W / 2.0f) * (fx - W / 2.0f) / ((W * 0.22f) * (W * 0.22f)) + (fy - H * 1.05f) * (fy - H * 1.05f) / ((H * 0.5f) * (H * 0.5f)) < 1;
            float* p = img.data() + ((std::size_t)y * W + x) * 3;
            if (body) p[0] = 0.2f, p[1] = 0.3f, p[2] = 0.6f;
            if (head) p[0] = 0.85f, p[1] = 0.65f, p[2] = 0.5f;
            fig[(std::size_t)y * W + x] = head || body;
        }
    std::vector<float> mask((std::size_t)W * H, -1.0f);
    net.run(img.data(), mask.data());
    long long sum = 0;
    for (float v : mask) sum += std::lround(std::clamp(v, 0.0f, 1.0f) * 255);
    CHECK(std::llabs(sum - 723492) < 7235);   // within 1% of what numpy and TensorFlow Lite get
    auto at = [&](int y, int x) { return std::lround(mask[(std::size_t)y * W + x] * 255); };
    CHECK(at(55, 128) >= 250 && at(40, 128) >= 250);   // the face
    CHECK(at(20, 20) <= 3 && at(72, 200) <= 3 && at(140, 250) <= 3 && at(100, 100) <= 3);   // the wall
    {   // running it again gives the same (no state carried between frames)
        std::vector<float> again((std::size_t)W * H);
        net.run(img.data(), again.data());
        CHECK(again == mask);
    }
    // Damaged files are refused, not run.
    CHECK(!net.load(bytes, 20, err) && !err.empty());
    {
        std::vector<std::uint8_t> cut(bytes, bytes + size / 2);
        Network n2;
        CHECK(!n2.load(cut.data(), cut.size(), err) && !n2.loaded());
        std::vector<std::uint8_t> bad(bytes, bytes + size);
        bad[3] = 'X';
        CHECK(!n2.load(bad.data(), bad.size(), err));
        bad = std::vector<std::uint8_t>(bytes, bytes + size);
        bad[44] = 99;   // the first operation's kind
        CHECK(!n2.load(bad.data(), bad.size(), err));
    }
    // The input from a camera's BGRA picture: averaged, RGB order, 0..1.
    {
        const int w = 1280, h = 720;
        std::vector<std::uint8_t> bgra((std::size_t)w * h * 4);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                std::uint8_t* p = bgra.data() + ((std::size_t)y * w + x) * 4;
                p[0] = 10, p[1] = 20, p[2] = x < w / 2 ? 255 : 0, p[3] = 255;
            }
        std::vector<float> in;
        inputFromBgra(bgra.data(), w, h, w * 4, 256, 144, in);
        CHECK(in.size() == 256u * 144 * 3);
        CHECK(std::fabs(in[0] - 1.0f) < 1e-5f && std::fabs(in[1] - 20 / 255.0f) < 1e-5f && std::fabs(in[2] - 10 / 255.0f) < 1e-5f);
        CHECK(in[(size_t)(10 * 256 + 200) * 3] == 0.0f);
        inputFromBgra(nullptr, w, h, w * 4, 256, 144, in);
        CHECK(in.size() == 256u * 144 * 3 && in[0] == 0.0f);
    }
    // Bytes for the graphics card, eased against the last frame.
    {
        std::vector<std::uint8_t> prev;
        toBytes({0.0f, 1.0f, 0.5f, 2.0f}, prev, 0.5f);
        CHECK(prev == (std::vector<std::uint8_t>{0, 255, 128, 255}));
        toBytes({1.0f, 0.0f, 0.5f, 0.0f}, prev, 0.5f);
        CHECK(prev[0] == 128 && prev[1] == 128 && prev[2] == 128 && prev[3] == 128);
        toBytes({1.0f}, prev, 0.5f);   // another size: no easing
        CHECK(prev.size() == 1 && prev[0] == 255);
    }
    // Settings.
    {
        Effect e;
        CHECK(!e.active() && e.background == Background::Keep);
        e.background = Background::Blur;
        e.blur = 3;
        e.edge = 1;
        e.framing = true;
        e.zoom = 3;
        CHECK(fromJson(toJson(e)) == e && e.active());
        const Effect odd = fromJson(R"({"background":"sparkles","blur":9,"edge":-4,"framing":"yes","zoom":2.6})");
        CHECK(odd.background == Background::Keep && odd.blur == 3 && odd.edge == 1 && !odd.framing && odd.zoom == 3);
        CHECK(fromJson("not json") == Effect{});
        CHECK(fromJson(R"({"background":"remove"})").background == Background::Remove);
        CHECK(blurRadius(1) < blurRadius(2) && blurRadius(2) < blurRadius(3));
        float lo, hi, lo3, hi3;
        edgeRange(1, lo, hi);
        edgeRange(3, lo3, hi3);
        CHECK(lo < hi && lo3 < lo && hi3 > hi);
    }
    // Where the person is, and the view round them.
    {
        std::vector<float> m((std::size_t)W * H, 0.0f);
        SBox b;
        CHECK(!personBox(m, W, H, b));   // nobody
        for (int y = 30; y < H; ++y)
            for (int x = 100; x < 160; ++x) m[(std::size_t)y * W + x] = 0.9f;
        m[5 * W + 5] = 1.0f;   // a stray speck doesn't stretch the box
        CHECK(personBox(m, W, H, b));
        CHECK(std::fabs(b.x - 100.0f / W) < 1e-4f && std::fabs(b.w - 60.0f / W) < 1e-4f && std::fabs(b.y - 30.0f / H) < 1e-4f);
        CHECK(!personBox(m, W, H - 200, b));
        {   // wide shoulders and arms lower down don't widen the head-and-shoulders box
            std::vector<float> wide = m;
            for (int y = 100; y < H; ++y)
                for (int x = 40; x < 220; ++x) wide[(std::size_t)y * W + x] = 0.9f;
            SBox u;
            CHECK(personBox(wide, W, H, u) && std::fabs(u.w - 60.0f / W) < 1e-4f && u.y + u.h < 100.0f / H);
        }
        const SBox f1 = frameFor(b, 1, 16.0f / 9), f3 = frameFor(b, 3, 16.0f / 9);
        CHECK(f3.w < f1.w && std::fabs(f1.w - f1.h) < 1e-6f);   // closer at 3; the picture's own shape
        for (const SBox& f : {f1, f3}) {
            CHECK(f.x >= 0 && f.y >= 0 && f.x + f.w <= 1.0001f && f.y + f.h <= 1.0001f);
            CHECK(f.y <= b.y);   // the top of the head is in view
            CHECK(std::fabs((f.x + f.w / 2) - (b.x + b.w / 2)) < 0.02f || f.x == 0 || f.x + f.w >= 0.999f);
        }
        const SBox edge = frameFor({0.9f, 0.0f, 0.1f, 1.0f}, 3, 16.0f / 9);   // at the picture's edge: kept inside
        CHECK(edge.x + edge.w <= 1.0001f && edge.y >= 0);
        Framer fr;
        CHECK(fr.current().w == 1.0f);
        SBox cur{};
        for (int i = 0; i < 120; ++i) cur = fr.step(f3, true, 1 / 30.0f);   // four seconds: there
        CHECK(std::fabs(cur.w - f3.w) < 0.01f && std::fabs(cur.x - f3.x) < 0.01f);
        SBox nudged = f3;
        nudged.x += 0.01f;   // a small shift: the view holds still
        for (int i = 0; i < 60; ++i) cur = fr.step(nudged, true, 1 / 30.0f);
        CHECK(std::fabs(cur.x - f3.x) < 0.005f);
        SBox half = fr.step(f3, false, 1.0f);   // lost for a second: stays
        CHECK(std::fabs(half.w - f3.w) < 0.02f);
        for (int i = 0; i < 200; ++i) cur = fr.step(f3, false, 1 / 30.0f);   // lost for longer: back out
        CHECK(cur.w > 0.98f);
        const SBox first = fr.step(f1, true, 0.0f);   // no time passed: nothing moves
        CHECK(std::fabs(first.w - cur.w) < 1e-6f);
    }
}

// The local control channel for the Stream Deck plug-in (0.34): requests, lines and replies.
static void testControl() {
    using namespace ncap::control;
    using ncap::hotkeys::Action;
    Request r = parse(R"({"id": 7, "do": "scene", "target": "Gaming"})");
    CHECK(r.kind == Request::Kind::Do && r.id == 7 && r.action == Action::Scene && r.target == "Gaming");
    r = parse(R"({"id":8,"do":"toggle-record"})");
    CHECK(r.kind == Request::Kind::Do && r.action == Action::ToggleRecord && r.target.empty());
    r = parse(R"({"id":9,"get":"state"})");
    CHECK(r.kind == Request::Kind::GetState && r.id == 9);
    r = parse(R"({"id":1,"hello":"NorthRay Stream Deck","version":1})");
    CHECK(r.kind == Request::Kind::Hello && r.client == "NorthRay Stream Deck");
    // Refused, with a reason, and never run.
    CHECK(parse("not json").kind == Request::Kind::Bad && !parse("not json").error.empty());
    CHECK(parse("[1,2]").kind == Request::Kind::Bad);
    CHECK(parse(R"({"id":2,"do":"format-disk"})").kind == Request::Kind::Bad);
    CHECK(parse(R"({"id":2,"do":"scene"})").kind == Request::Kind::Bad);   // which scene?
    CHECK(parse(R"({"id":2,"do":"scene","target":7})").kind == Request::Kind::Bad);
    CHECK(parse(R"({"id":2,"get":"keys"})").kind == Request::Kind::Bad);
    CHECK(parse(R"({"id":2,"do":"scene","target":")" + std::string(300, 'x') + "\"}").kind == Request::Kind::Bad);
    CHECK(parse(R"({"id":3,"do":5})").kind == Request::Kind::Bad && parse(R"({"id":3,"do":5})").id == 3);
    CHECK(parse(std::string(kMaxLine + 10, ' ')).kind == Request::Kind::Bad);
    // Every hotkey action can be asked for by its key.
    for (int i = 0; i < ncap::hotkeys::kActions; ++i) {
        const Action a = (Action)i;
        const std::string line = std::string(R"({"do":")") + ncap::hotkeys::actionKey(a) + R"(","target":"x"})";
        CHECK(parse(line).kind == Request::Kind::Do && parse(line).action == a);
    }
    // Lines: split however they arrive; \r\n and blank lines handled; a runaway line stops the reader.
    {
        LineReader lr;
        std::string line;
        const std::string part1 = "{\"a\":1}\r\n\n{\"b\"";
        lr.feed(part1.data(), part1.size());
        CHECK(lr.next(line) && line == "{\"a\":1}");
        CHECK(!lr.next(line));
        lr.feed(":2}\n", 4);
        CHECK(lr.next(line) && line == "{\"b\":2}" && !lr.next(line) && !lr.overflow());
        LineReader big;
        const std::string chunk(4096, 'a');
        for (int i = 0; i < 5; ++i) big.feed(chunk.data(), chunk.size());
        CHECK(big.overflow() && !big.next(line));
    }
    // Replies and the state.
    {
        const nlohmann::json ok = nlohmann::json::parse(reply(4, ""));
        CHECK(ok["id"] == 4 && ok["ok"] == true && !ok.contains("error"));
        const nlohmann::json no = nlohmann::json::parse(reply(5, "There's no scene called X."));
        CHECK(no["ok"] == false && no["error"] == "There's no scene called X.");
        State st;
        st.scene = "Just chatting";
        st.program = "Just chatting";
        st.recording = true;
        st.scenes = {"Gaming", "Just chatting"};
        st.audio = {{"Mic/Aux", true}, {"Desktop Audio", false}};
        st.sounds = {"Applause"};
        st.sources = {"Camera"};
        const nlohmann::json e = nlohmann::json::parse(stateEvent(st));
        CHECK(e["event"] == "state" && e["state"]["recording"] == true && e["state"]["streaming"] == false);
        CHECK(e["state"]["scenes"].size() == 2 && e["state"]["audio"][0]["muted"] == true && e["state"]["sounds"][0] == "Applause");
        const nlohmann::json sr = nlohmann::json::parse(stateReply(6, st));
        CHECK(sr["id"] == 6 && sr["state"]["scene"] == "Just chatting");
        st.scene = std::string("bad \xff utf-8");   // a name that isn't valid UTF-8 doesn't break the line
        CHECK(nlohmann::json::parse(stateEvent(st), nullptr, false).is_object());
        const nlohmann::json h = nlohmann::json::parse(helloReply(1, "0.34.0"));
        CHECK(h["protocol"] == kProtocol && h["version"] == "0.34.0");
        CHECK(stateEvent(st).find('\n') == std::string::npos);   // one line each
    }
}

static void testVertical() {
    using namespace ncap;
    auto near = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
    // Not placed: the main layout scaled to the vertical canvas's width, centred.
    Transform m;
    m.x = 960;
    m.y = 540;
    m.width = 960;
    m.height = 540;
    m.opacity = 0.5f;
    m.rotation = 10;
    Transform v = autoVertical(m, 1920, 1080, 1080, 1920, 0, 0, false);
    const float s = 1080.0f / 1920.0f, oy = (1920 - 1080 * s) / 2;
    CHECK(near(v.x, 960 * s) && near(v.y, oy + 540 * s) && near(v.width, 960 * s) && near(v.height, 540 * s) && v.opacity == 0.5f && v.rotation == 10);
    // Its own size (0) becomes the source's, scaled.
    m.width = m.height = 0;
    v = autoVertical(m, 1920, 1080, 1080, 1920, 640, 360, false);
    CHECK(near(v.width, 640 * s) && near(v.height, 360 * s));
    // A scene inside (or a group): the same fractions of the vertical canvas.
    Transform whole;   // covering the main canvas, at its own size
    v = autoVertical(whole, 1920, 1080, 1080, 1920, 1920, 1080, true);
    CHECK(near(v.x, 0) && near(v.y, 0) && near(v.width, 1080) && near(v.height, 1920));
    // The collection: placed, hidden, reset, saved and loaded.
    SceneCollection c;
    const Id src = c.addSource(SourceKind::Colour, "Box", "{}");
    Transform t;
    t.width = 400;
    t.height = 300;
    const Id it = c.addItem(c.current(), src, t);
    CHECK(!c.verticalOn && c.verticalWidth == 1080 && c.verticalHeight == 1920);
    const SceneItem* i = c.item(c.current(), it);
    CHECK(!i->vertical.placed && shownVertically(*i));
    Transform auto1 = c.verticalTransform(*i, 400, 300, false);
    CHECK(near(auto1.width, 400 * s));
    Transform mine;
    mine.x = 100;
    mine.y = 1200;
    mine.width = 880;
    mine.height = 660;
    CHECK(c.setVerticalTransform(c.current(), it, mine) && c.setVerticalHidden(c.current(), it, true));
    {   // changing the canvases is counted, so the window saves it
        const auto n = c.changes();
        c.setVerticalCanvas(true, 720, 1280);
        CHECK(c.changes() == n + 1);
        c.setVerticalCanvas(true, 720, 1280);
        CHECK(c.changes() == n + 1);
        c.setCanvas(1280, 720);
        CHECK(c.changes() == n + 2 && c.canvasWidth == 1280);
        c.setCanvas(1920, 1080);
    }
    SceneCollection back;
    CHECK(back.fromJson(c.toJson()));
    const SceneItem* bi = back.item(back.current(), it);
    CHECK(bi && back.verticalOn && back.verticalWidth == 720 && back.verticalHeight == 1280);
    CHECK(bi->vertical.placed && bi->vertical.hidden && !shownVertically(*bi) && bi->vertical.transform.y == 1200 && bi->vertical.transform.width == 880);
    CHECK(near(back.verticalTransform(*bi, 400, 300, false).x, 100));
    // Moving it on the main canvas leaves its vertical place alone.
    Transform moved = bi->transform;
    moved.x = 50;
    back.setTransform(back.current(), it, moved);
    CHECK(back.item(back.current(), it)->vertical.transform.x == 100);
    CHECK(back.resetVertical(back.current(), it) && !back.item(back.current(), it)->vertical.placed);
    // An old collection without a vertical canvas loads with it off.
    SceneCollection old;
    CHECK(old.fromJson(R"({"scenes":[{"id":"s1","name":"A","items":[]}]})") && !old.verticalOn && old.verticalHeight == 1920);
    // A group starts covering the vertical canvas too.
    SceneCollection g;
    const Id a = g.addSource(SourceKind::Colour, "A", "{}"), b = g.addSource(SourceKind::Colour, "B", "{}");
    const Id ia = g.addItem(g.current(), a), ib = g.addItem(g.current(), b);
    std::string err;
    const Id grp = g.groupItems(g.current(), {ia, ib}, err);
    const SceneItem* gi = g.item(g.current(), grp);
    CHECK(gi && gi->vertical.placed && gi->vertical.transform.width == 1080 && gi->vertical.transform.height == 1920);
    // A duplicated scene keeps the vertical places.
    const Id dup = back.duplicateScene(back.current());
    back.setVerticalTransform(back.current(), it, mine);
    const Id dup2 = back.duplicateScene(back.current());
    CHECK(back.scene(dup2) && back.scene(dup2)->items.size() == 1 && back.scene(dup2)->items[0].vertical.placed && back.scene(dup) &&
          !back.scene(dup)->items[0].vertical.placed);
}

static void testWeb() {
    using namespace ncap;
    // Addresses
    CHECK(web::normaliseUrl("example.com/alerts") == "https://example.com/alerts");
    CHECK(web::normaliseUrl("  https://Example.com/a?b=1  ") == "https://Example.com/a?b=1");
    CHECK(web::normaliseUrl("HTTP://example.com") == "http://example.com");
    CHECK(web::normaliseUrl("localhost:8080/overlay") == "http://localhost:8080/overlay");
    CHECK(web::normaliseUrl("http://127.0.0.1:5000/") == "http://127.0.0.1:5000/");
    CHECK(web::normaliseUrl("example.com:8443/x") == "https://example.com:8443/x");
    CHECK(web::normaliseUrl("C:\\Overlays\\my clock.html") == "file:///C:/Overlays/my%20clock.html");
    CHECK(web::normaliseUrl("file:///C:/a.html") == "file:///C:/a.html");
    CHECK(web::normaliseUrl("\"C:\\a.html\"") == "file:///C:/a.html");
    CHECK(web::normaliseUrl("javascript:alert(1)").empty());
    CHECK(web::normaliseUrl("JavaScript:alert(1)").empty());
    CHECK(web::normaliseUrl("data:text/html,<b>x</b>").empty());
    CHECK(web::normaliseUrl("ftp://example.com").empty());
    CHECK(web::normaliseUrl("ms-settings:privacy").empty());
    CHECK(web::normaliseUrl("about:blank").empty());
    CHECK(web::normaliseUrl("").empty());
    CHECK(web::normaliseUrl("two words").empty());
    CHECK(web::normaliseUrl("alerts").empty());          // a word, not a site
    CHECK(web::normaliseUrl("https://").empty());
    CHECK(web::normaliseUrl("https://exa mple.com").empty());
    CHECK(web::normaliseUrl("https://bad_host!.com").empty());
    CHECK(web::isLocalFile("file:///C:/a.html") && !web::isLocalFile("https://a.com"));
    // Names and profile folders
    CHECK(web::nameFor("https://www.example.com/alerts?id=3") == "example.com");
    CHECK(web::nameFor("http://localhost:8080/x") == "localhost");
    CHECK(web::nameFor("https://user@chat.example.org:443/") == "chat.example.org");
    CHECK(web::nameFor("file:///C:/Overlays/my%20clock.html") == "my clock.html");
    CHECK(web::profileKey("https://a.example.com/x") == web::profileKey("https://a.example.com/y"));
    CHECK(web::profileKey("https://a.example.com/") != web::profileKey("https://b.example.com/"));
    CHECK(web::profileKey("https://www.example.com/") == web::profileKey("https://example.com/"));
    CHECK(web::profileKey("file:///C:/a.html") == "files" && web::profileKey("https://a.com").size() == 16);
    // Settings round trip and defaults
    {
        web::Page p = web::parse("not json");
        CHECK(p.width == 1920 && p.height == 1080 && p.fps == 30 && p.sound == web::Sound::Speakers && p.css == web::kDefaultCss);
        p.url = "https://example.com";
        p.width = 400;
        p.height = 300;
        p.fps = 60;
        p.css = "body{color:red}";
        p.sound = web::Sound::Mixer;
        p.reloadWhenShown = true;
        p.zoom = 1.5;
        const web::Page q = web::parse(web::toJson(p));
        CHECK(q.url == p.url && q.width == 400 && q.height == 300 && q.fps == 60 && q.css == p.css && q.sound == web::Sound::Mixer &&
              q.reloadWhenShown && !q.pauseWhenHidden && q.zoom == 1.5);
        const web::Page r = web::parse(R"({"width":1,"height":99999,"fps":500,"zoom":10,"sound":"loud"})");
        CHECK(r.width == web::kMinSide && r.height == web::kMaxSide && r.fps == 60 && r.zoom == 4.0 && r.sound == web::Sound::Speakers);
        CHECK(web::describe(q) == "400 \u00D7 300 \u00B7 60 fps \u00B7 sound in the mixer");
    }
    CHECK(web::soundFromKey(web::soundKey(web::Sound::Muted)) == web::Sound::Muted);
    // The CSS script quotes the text safely
    {
        const std::string js = web::cssScript("a{content:\"x\"}\n</style><script>alert(1)</script>\xE2\x80\xA8");
        CHECK(js.find("\\\"x\\\"") != std::string::npos);
        CHECK(js.find("\\n") != std::string::npos);
        CHECK(js.find('\n') == std::string::npos);
        CHECK(js.find("\\u2028") != std::string::npos);
        CHECK(js.find("northray-capture-css") != std::string::npos);
    }
    // Sizes
    {
        int w = 0, h = 0;
        CHECK(web::parseSize("1280x720", w, h) && w == 1280 && h == 720);
        CHECK(web::parseSize("800 \u00D7 600", w, h) && w == 800 && h == 600);
        CHECK(!web::parseSize("10x10", w, h) && w == 800);
        CHECK(!web::parseSize("x720", w, h) && !web::parseSize("12a4x5", w, h) && !web::parseSize("99999x5000", w, h));
    }
    // Send to Capture
    {
        web::Request r;
        CHECK(!web::requestFromArgs({"--collection", "Main"}, r));
        CHECK(web::requestFromArgs({"--add-web", "example.com/chat", "--size", "400x800"}, r));
        CHECK(r.url == "https://example.com/chat" && r.name == "example.com" && r.width == 400 && r.height == 800);
        CHECK(web::requestFromArgs({"--name", "  Chat  ", "--add-web", "https://example.com/"}, r) && r.name == "Chat" && r.width == 1920);
        CHECK(web::requestFromArgs({"--add-web", "javascript:alert(1)"}, r) && r.url.empty() && r.name.empty());
        web::Request back;
        r = {};
        CHECK(web::requestFromArgs({"--add-web", "example.com", "--name", "Alerts", "--size", "1280x720"}, r));
        CHECK(web::requestFromJson(web::requestToJson(r), back) && back.url == r.url && back.name == "Alerts" && back.width == 1280 && back.height == 720);
        CHECK(!web::requestFromJson(R"({"collection":"x"})", back));
        CHECK(web::requestFromJson(R"({"addWeb":"data:text/html,x","width":5})", back) && back.url.empty() && back.width == web::kMinSide);
        CHECK(web::requestFromJson(R"({"addWeb":"example.com","name":")" + std::string(200, 'n') + R"("})", back) && back.name.size() == 80);
    }
}

static void testInk() {
    using namespace ncap;
    CHECK(ink::toolFromKey("arrow") == ink::Tool::Arrow && ink::toolFromKey("nonsense") == ink::Tool::Pen);
    CHECK(std::string(ink::toolKey(ink::Tool::Highlighter)) == "highlighter");
    CHECK(ink::palette().size() == 6);
    ink::Board b;
    const ink::Rgba red{255, 0, 0, 255};
    b.begin(ink::Tool::Pen, red, 10, {10, 50.25f});
    b.extend({10.2f, 50.3f});   // too close: skipped
    CHECK(b.strokes().back().points.size() == 1);
    b.extend({90, 50.25f});
    b.end(1.0);
    CHECK(!b.drawing() && b.strokes().size() == 1 && b.strokes()[0].finished == 1.0);
    std::vector<std::uint8_t> px;
    ink::render(b, 1.0, 100, 100, px);
    CHECK(px.size() == 100 * 100 * 4);
    auto at = [&](int x, int y) { return &px[((std::size_t)y * 100 + x) * 4]; };
    CHECK(at(50, 50)[3] == 255 && at(50, 50)[2] == 255 && at(50, 50)[0] == 0);   // on the line: solid red
    CHECK(at(50, 20)[3] == 0);                                                   // well off it: clear
    CHECK(at(50, 55)[3] > 0 && at(50, 55)[3] < 255);                             // the soft edge (radius 5)
    // A highlighter is see-through and doesn't darken where it crosses itself.
    ink::Board h;
    h.begin(ink::Tool::Highlighter, {255, 255, 0, 255}, 10, {10, 50});
    h.extend({90, 50});
    h.extend({10, 50});
    h.end(0);
    ink::render(h, 0, 100, 100, px);
    CHECK(at(50, 50)[3] == (std::uint8_t)std::lround(0.42f * 255));
    // An arrow has a shaft and a two-stroke head; a box has four sides.
    ink::Stroke ar;
    ar.tool = ink::Tool::Arrow;
    ar.points = {{0, 0}, {100, 0}};
    auto segs = ink::segments(ar);
    CHECK(segs.size() == 3 && segs[1].first.x == 100 && segs[1].second.x < 100 && segs[2].second.x < 100);
    CHECK(segs[1].second.y * segs[2].second.y < 0);   // one each side
    ink::Stroke bx;
    bx.tool = ink::Tool::Box;
    bx.points = {{10, 10}, {40, 30}};
    CHECK(ink::segments(bx).size() == 4);
    // An arrow keeps only its two ends while it's drawn.
    ink::Board a2;
    a2.begin(ink::Tool::Arrow, red, 6, {0, 0});
    a2.extend({5, 5});
    a2.extend({50, 50});
    CHECK(a2.strokes().back().points.size() == 2 && a2.strokes().back().points[1].x == 50);
    // Undo and clear.
    const auto s0 = b.serial();
    CHECK(b.undo() && b.empty() && b.serial() != s0 && !b.undo());
    b.begin(ink::Tool::Pen, red, 4, {1, 1});
    b.end(0);
    b.clear();
    CHECK(b.empty());
    // Fading: full for fadeSeconds, then over a second, then pruned.
    ink::Board f;
    f.fadeSeconds = 3;
    f.begin(ink::Tool::Pen, red, 4, {1, 1});
    f.extend({20, 20});
    CHECK(f.strength(f.strokes()[0], 100) == 1);   // still being drawn: never fades
    f.end(10);
    CHECK(f.strength(f.strokes()[0], 12.9) == 1 && !f.fading(12.9));
    CHECK(std::fabs(f.strength(f.strokes()[0], 13.5) - 0.5f) < 1e-4f && f.fading(13.5));
    CHECK(!f.prune(13.5) && f.prune(14.1) && f.empty());
    // Off the picture: nothing drawn, nothing broken.
    ink::Board off;
    off.begin(ink::Tool::Pen, red, 4, {-500, -500});
    off.extend({-400, -400});
    off.end(0);
    ink::render(off, 0, 50, 50, px);
    bool any = false;
    for (std::size_t i = 3; i < px.size(); i += 4) any |= px[i] != 0;
    CHECK(!any);
}

// A small EBML reader for checking the WebM writer: (id, payload offset, payload size) of each child.
struct EbmlEl { std::uint32_t id; std::size_t at, size; };
static bool ebmlChildren(const std::vector<std::uint8_t>& b, std::size_t from, std::size_t to, std::vector<EbmlEl>& out) {
    std::size_t p = from;
    while (p < to) {
        int n = 1;
        while (n <= 4 && !(b[p] & (0x80 >> (n - 1)))) n++;
        if (n > 4 || p + n > to) return false;
        std::uint32_t id = 0;
        for (int i = 0; i < n; i++) id = (id << 8) | b[p + i];
        p += n;
        int m = 1;
        while (m <= 8 && !(b[p] & (0x80 >> (m - 1)))) m++;
        if (m > 8 || p + m > to) return false;
        std::uint64_t size = b[p] & (0xFF >> m);
        for (int i = 1; i < m; i++) size = (size << 8) | b[p + i];
        p += m;
        if (p + size > to) return false;
        out.push_back({id, p, (std::size_t)size});
        p += size;
    }
    return p == to;
}
static const EbmlEl* ebmlFind(const std::vector<EbmlEl>& v, std::uint32_t id, int nth = 0) {
    for (auto& e : v)
        if (e.id == id && nth-- == 0) return &e;
    return nullptr;
}
static std::uint64_t ebmlUint(const std::vector<std::uint8_t>& b, const EbmlEl& e) {
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < e.size; i++) v = (v << 8) | b[e.at + i];
    return v;
}

static void testWebm() {
    std::printf("webm\n");
    using namespace ncap::webm;
    // Colour: BT.709 studio range.
    auto px = [](int w, int h, std::uint8_t b, std::uint8_t g, std::uint8_t r, std::uint8_t a) {
        std::vector<std::uint8_t> v((std::size_t)w * h * 4);
        for (std::size_t i = 0; i < v.size(); i += 4) v[i] = b, v[i + 1] = g, v[i + 2] = r, v[i + 3] = a;
        return v;
    };
    Planes pl;
    auto white = px(4, 2, 255, 255, 255, 255);
    toI420(white.data(), 4, 2, 16, false, pl);
    CHECK(pl.y.size() == 8 && pl.u.size() == 2 && pl.y[0] == 235 && pl.u[0] == 128 && pl.v[1] == 128 && pl.a.empty());
    auto black = px(3, 3, 0, 0, 0, 255);
    toI420(black.data(), 3, 3, 12, true, pl);
    CHECK(pl.y[8] == 16 && pl.u.size() == 4 && pl.u[3] == 128 && pl.a.size() == 9 && pl.a[4] == 255);
    auto red = px(2, 2, 0, 0, 255, 255);
    toI420(red.data(), 2, 2, 8, false, pl);
    CHECK(pl.y[0] == 63 && pl.u[0] == 102 && pl.v[0] == 240);
    auto blue = px(2, 2, 255, 0, 0, 255);
    toI420(blue.data(), 2, 2, 8, false, pl);
    CHECK(pl.y[0] == 32 && pl.u[0] == 240 && (pl.v[0] == 118 || pl.v[0] == 119));
    // A soft edge: one opaque red pixel among see-through black ones keeps red's colour (not darkened).
    auto edge = px(2, 2, 0, 0, 0, 0);
    edge[2] = 255, edge[3] = 255;
    toI420(edge.data(), 2, 2, 8, true, pl);
    CHECK(pl.u[0] == 102 && pl.v[0] == 240 && pl.a[0] == 255 && pl.a[1] == 0 && pl.y[0] == 63 && pl.y[1] == 16);
    // All see-through: a plain average.
    auto clear = px(2, 2, 255, 255, 255, 0);
    toI420(clear.data(), 2, 2, 8, true, pl);
    CHECK(pl.u[0] == 128 && pl.a[3] == 0);
    CHECK(opaque(white.data(), 4, 2, 16) && !opaque(edge.data(), 2, 2, 8));

    // The file, from made-up frames.
    Track t;
    t.width = 64, t.height = 36, t.fps = 25, t.alpha = true;
    std::vector<Frame> fr;
    for (int i = 0; i < 80; i++) {
        Frame f;
        f.timeMs = i * 40;
        f.durationMs = i == 79 ? 1500 : 40;
        f.key = i % 50 == 0;
        f.data = {(std::uint8_t)i, 1, 2};
        f.alpha = {(std::uint8_t)i, 9};
        fr.push_back(f);
    }
    const auto file = mux(t, fr, "NorthRay Capture test");
    CHECK(!file.empty());
    std::vector<EbmlEl> top;
    CHECK(ebmlChildren(file, 0, file.size(), top) && top.size() == 2 && top[0].id == 0x1A45DFA3 && top[1].id == 0x18538067);
    if (top.size() == 2) {
        std::vector<EbmlEl> head, seg;
        ebmlChildren(file, top[0].at, top[0].at + top[0].size, head);
        const EbmlEl* dt = ebmlFind(head, 0x4282);
        CHECK(dt && std::string((const char*)&file[dt->at], dt->size) == "webm");
        CHECK(ebmlChildren(file, top[1].at, top[1].at + top[1].size, seg));
        CHECK(seg.size() >= 5 && seg[0].id == 0x114D9B74 && seg[1].id == 0x1549A966 && seg[2].id == 0x1654AE6B && seg.back().id == 0x1C53BB6B);
        // The seek head's positions point at the elements' starts (their IDs).
        std::vector<EbmlEl> seeks;
        ebmlChildren(file, seg[0].at, seg[0].at + seg[0].size, seeks);
        CHECK(seeks.size() == 3);
        for (auto& sk : seeks) {
            std::vector<EbmlEl> kv;
            ebmlChildren(file, sk.at, sk.at + sk.size, kv);
            const EbmlEl* pos = ebmlFind(kv, 0x53AC);
            const EbmlEl* id = ebmlFind(kv, 0x53AB);
            if (!pos || !id) { CHECK(false); continue; }
            const std::size_t at = top[1].at + (std::size_t)ebmlUint(file, *pos);
            CHECK(at + id->size <= file.size() && std::memcmp(&file[at], &file[id->at], id->size) == 0);
        }
        // Info: milliseconds; duration = last frame's end.
        std::vector<EbmlEl> info;
        ebmlChildren(file, seg[1].at, seg[1].at + seg[1].size, info);
        const EbmlEl* scale = ebmlFind(info, 0x2AD7B1);
        const EbmlEl* dur = ebmlFind(info, 0x4489);
        CHECK(scale && ebmlUint(file, *scale) == 1000000 && dur && dur->size == 8);
        if (dur) {
            const std::uint64_t bits = ebmlUint(file, *dur);
            double d;
            std::memcpy(&d, &bits, 8);
            CHECK(d == 79 * 40 + 1500);
        }
        // Track: VP9, alpha mode 1, 64 × 36.
        std::vector<EbmlEl> tracks, entry, video;
        ebmlChildren(file, seg[2].at, seg[2].at + seg[2].size, tracks);
        CHECK(tracks.size() == 1);
        if (tracks.size() == 1) {
            ebmlChildren(file, tracks[0].at, tracks[0].at + tracks[0].size, entry);
            const EbmlEl* codec = ebmlFind(entry, 0x86);
            CHECK(codec && std::string((const char*)&file[codec->at], codec->size) == "V_VP9");
            const EbmlEl* v = ebmlFind(entry, 0xE0);
            const EbmlEl* dd = ebmlFind(entry, 0x23E383);
            CHECK(dd && ebmlUint(file, *dd) == 40000000);
            if (v) ebmlChildren(file, v->at, v->at + v->size, video);
            const EbmlEl* am = ebmlFind(video, 0x53C0);
            const EbmlEl* pw = ebmlFind(video, 0xB0);
            CHECK(am && ebmlUint(file, *am) == 1 && pw && ebmlUint(file, *pw) == 64);
        }
        // Clusters: every frame once, in order, each with its alpha; keyframes have no ReferenceBlock; the last has
        // its own duration; cues point at clusters starting with a keyframe.
        int blocks = 0, clusters = 0, withAlpha = 0, refs = 0;
        bool ordered = true, lastDur = false;
        std::int64_t prev = -1;
        for (auto& c : seg) {
            if (c.id != 0x1F43B675) continue;
            clusters++;
            std::vector<EbmlEl> ce;
            ebmlChildren(file, c.at, c.at + c.size, ce);
            const EbmlEl* tc = ebmlFind(ce, 0xE7);
            const std::int64_t base = tc ? (std::int64_t)ebmlUint(file, *tc) : -1;
            for (auto& g : ce) {
                if (g.id != 0xA0) continue;
                std::vector<EbmlEl> ge;
                ebmlChildren(file, g.at, g.at + g.size, ge);
                const EbmlEl* blk = ebmlFind(ge, 0xA1);
                if (!blk) { ordered = false; continue; }
                const std::int64_t when = base + (std::int16_t)((file[blk->at + 1] << 8) | file[blk->at + 2]);
                const int index = file[blk->at + 4];
                if (when <= prev || when != index * 40) ordered = false;
                prev = when;
                blocks++;
                if (ebmlFind(ge, 0xFB)) refs++;
                if (ebmlFind(ge, 0x75A1)) withAlpha++;
                const EbmlEl* bd = ebmlFind(ge, 0x9B);
                if (bd && index == 79 && ebmlUint(file, *bd) == 1500) lastDur = true;
            }
        }
        CHECK(blocks == 80 && withAlpha == 80 && refs == 78 && ordered && lastDur && clusters >= 2);
        std::vector<EbmlEl> cues;
        ebmlChildren(file, seg.back().at, seg.back().at + seg.back().size, cues);
        CHECK(cues.size() == 2);
    }
    // Without alpha: SimpleBlocks, keyframes flagged; only the last needs a BlockGroup.
    t.alpha = false;
    for (auto& f : fr) f.alpha.clear();
    const auto plain = mux(t, fr, "test");
    CHECK(!plain.empty() && plain.size() < file.size());
    // Refused: nothing, times going back, no alpha on an alpha track, not starting with a keyframe.
    CHECK(mux(t, {}, "x").empty());
    auto back = fr;
    back[5].timeMs = back[4].timeMs;
    CHECK(mux(t, back, "x").empty());
    t.alpha = true;
    CHECK(mux(t, fr, "x").empty());
    t.alpha = false;
    auto nokey = fr;
    nokey[0].key = false;
    CHECK(mux(t, nokey, "x").empty());

    // The real encoder, where it's built in: a see-through picture with a moving square.
    if (Vp9Encoder::available()) {
        Vp9Encoder enc;
        Settings st;
        st.width = 160, st.height = 90, st.fps = 25, st.alpha = true, st.speed = 8;
        std::string err;
        CHECK(enc.begin(st, err));
        std::vector<std::uint8_t> img((std::size_t)160 * 90 * 4);
        bool ok = true;
        for (int i = 0; i < 60 && ok; i++) {
            std::fill(img.begin(), img.end(), 0);
            for (int y = 20; y < 70; y++)
                for (int x = 0; x < 160; x++) {
                    std::uint8_t* p = &img[((std::size_t)y * 160 + x) * 4];
                    const bool square = x >= i * 2 && x < i * 2 + 40;
                    p[0] = square ? 40 : 200, p[1] = square ? 200 : 60, p[2] = square ? 240 : 20, p[3] = square ? 255 : (std::uint8_t)(x * 255 / 159);
                }
            ok = enc.add(img.data(), 160 * 4, i == 59 ? 1000 : 40, err);
        }
        CHECK(ok && enc.frames() == 60);
        std::vector<std::uint8_t> out;
        CHECK(enc.finish(out, "NorthRay Capture test", err) && out.size() > 1000);
        std::vector<EbmlEl> t2;
        CHECK(ebmlChildren(out, 0, out.size(), t2) && t2.size() == 2);
        // For checking with ffmpeg/ffprobe (tools/capture/check-webm.sh).
        if (const char* path = std::getenv("NCAP_WEBM_OUT")) {
            if (FILE* f = std::fopen(path, "wb")) {
                std::fwrite(out.data(), 1, out.size(), f);
                std::fclose(f);
            }
        }
        Vp9Encoder bad;
        Settings tiny;
        tiny.width = 1, tiny.height = 1;
        CHECK(!bad.begin(tiny, err));
    } else {
        std::printf("  (no VP9 encoder in this build)\n");
    }
}

int main() {
    testThemes();
    testSkyStyles();
    testWritingCard();
    testScenes();
    testItemEditing();
    testPlacement();
    testAudio();
    testMedia();
    testRtmp();
    testRouting();
    testDiagnostics();
    testOAuth();
    testTransitions();
    testLive();
    testPointer();
    testNesting();
    testSourceUtil();
    testSceneFiles();
    testGroups();
    testDsp();
    testBorder();
    testDesign();
    testDesignLive();
    testDesignEffects();
    testDesignPictures();
    testTemplateLooks();
    testBrandKit();
    testChat();
    testTrackNames();
    testDucker();
    testMp4();
    testProfileNames();
    testWizard();
    testSoundboard();
    testVoiceEffects();
    testKeying();
    testAuroraSweep();
    testGif();
    testChecklist();
    testAutomation();
    testHotkeys();
    testAuroraSky();
    testFollow();
    testBrandVideos();
    testSceneTemplates();
    testGenres();
    testMusicCollection();
    testVisualiser();
    testAuroraPulse();
    testPlugins();
    testBackup();
    testObsPlacement();
    testObsImport();
    testGrade();
    testReplay();
    testInk();
    testWeb();
    testVertical();
    testSegment();
    testControl();
    testWebm();
    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}

// NorthRay Capture: scenes and sources as data (system 4). Portable and unit-tested; the capture,
// compositor and UI layers read and change it.
//
// A *source* is one thing that produces pictures or sound (a monitor, a window, a camera, an image,
// an application's audio). A *scene* is an ordered list of *items*, each placing a source on the
// canvas with its own transform. Several scenes can show the same source: the source is captured
// once and shared, so switching scenes never restarts a capture.
#pragma once

#include "ncap/border.hpp"
#include "ncap/keying.hpp"
#include "ncap/pointer_style.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ncap {

using Id = std::string;   // "s12": stable across renames and saves

enum class SourceKind {
    Display,          // a whole monitor
    Window,           // one application's window
    Region,           // part of a monitor
    Camera,           // webcam, USB or HDMI capture card (video)
    Image,
    Media,            // a video or sound file
    Text,
    Colour,
    Browser,
    Slideshow,        // the images in a folder, one after another
    Scene,            // another scene, nested
    InputAudio,       // microphone, capture card's audio, line in
    DesktopAudio,     // everything an output device plays (loopback), optionally minus some apps
    ApplicationAudio, // one application's sound (process loopback)
    Design,           // an overlay design (core/design), made in the designer
    Soundboard,       // buttons that play short sounds (core/soundboard); sound only
    AuroraSky,        // the live aurora background, drawn on the graphics card (core/aurora_sky)
    AuroraPulse,      // the aurora sky moving with the Stream mix's sound (core/visualiser)
};
const char* kindKey(SourceKind k);                       // "display", "app-audio"...
std::optional<SourceKind> kindFromKey(const std::string& key);
bool isAudioOnly(SourceKind k);
bool hasSound(SourceKind k);   // sound sources and media files: a channel in the mixer

struct Transform {
    float x = 0, y = 0;            // the item's top-left on the canvas, in canvas pixels
    float width = 0, height = 0;   // its size on the canvas (0 = the source's own size)
    float rotation = 0;            // degrees, clockwise, about the centre
    float cropLeft = 0, cropTop = 0, cropRight = 0, cropBottom = 0;   // source pixels
    float opacity = 1;
    bool flipH = false, flipV = false;   // mirrored left-right / upside down (before rotation)
};

struct Source {
    Id id;
    SourceKind kind = SourceKind::Colour;
    std::string name;
    std::string settings;   // the kind's own settings, as JSON (which monitor, which file...)
};

// A channel in the mixer: sound sources, media files, and web pages whose sound is set to have its own
// channel (0.31; the others play on the speakers or are muted).
bool hasSound(const Source& s);
// Its sound comes from its picture source (a file's or a web page's), not a device or program.
bool soundFromPicture(SourceKind k);

// An item's place on the vertical canvas (0.32). Until it's placed there, it follows its place on the
// main canvas (autoVertical); once moved, it keeps its own. It can also be hidden there alone.
struct VerticalPlace {
    bool placed = false;
    bool hidden = false;
    Transform transform;
};

struct SceneItem {
    Id id;
    Id source;
    Transform transform;
    VerticalPlace vertical;
    bool visible = true;
    bool locked = false;
    border::Style border;   // rounded corners, a ring and a glow (off unless set)
    keying::Key key;        // green screen (off unless set)
    pointer::Style pointer; // the pointer and clicks highlighted (screen captures; off unless set)
    // Following another item in the same scene (a facecam frame around its camera): kept at the same place
    // relative to it, as fractions of its size, and turned with it.
    struct Follow {
        Id item;                         // "" = not following
        float x = 0, y = 0, w = 1, h = 1;   // this item's rectangle in the other's (0..1 is its own rectangle)
        float rotation = 0;              // degrees, added to the other's
        bool operator==(const Follow&) const = default;
    } follow;
};

// The vertical canvas (0.32): a second canvas (1080×1920 to start) composed beside the main one from the
// same scenes, for destinations that want a portrait picture (Shorts, Reels, TikTok-style platforms).
// An item not yet placed there shows the main layout scaled to fit the vertical canvas's width, centred;
// a scene shown inside another (or a group) is composed at the vertical canvas's size from its own vertical
// layout, so it's placed by the same fractions of the canvas instead.
Transform autoVertical(const Transform& main, float mainW, float mainH, float vW, float vH, float srcW, float srcH, bool nested);
inline bool shownVertically(const SceneItem& i) { return i.visible && !i.vertical.hidden; }

struct Scene {
    Id id;
    std::string name;
    std::string folder;             // "" = not in a folder; the Scenes list groups by it
    std::vector<SceneItem> items;   // bottom first; the last is drawn on top
    std::vector<Id> mutes;          // sound sources muted while this scene is live (0.11: music off on the chatting scene)
};

class SceneCollection {
public:
    SceneCollection();   // one scene, "Scene"

    int canvasWidth = 1920, canvasHeight = 1080;
    bool verticalOn = false;                         // the vertical canvas is composed and can be edited
    int verticalWidth = 1080, verticalHeight = 1920;
    // Change the canvas sizes so the change is counted (and so saved); setting the fields alone isn't.
    void setCanvas(int w, int h);
    void setVerticalCanvas(bool on, int w, int h);
    // An item's transform on the vertical canvas: its own once placed, else autoVertical. `srcW`×`srcH` is
    // its source's size (the main canvas's for a scene inside); `nested` for a scene inside or a group.
    Transform verticalTransform(const SceneItem& i, float srcW, float srcH, bool nested) const;
    bool setVerticalTransform(const Id& scene, const Id& item, const Transform& t);   // placed from now on
    bool resetVertical(const Id& scene, const Id& item);                              // follows the main layout again
    bool setVerticalHidden(const Id& scene, const Id& item, bool hidden);

    const std::vector<Scene>& scenes() const { return scenes_; }
    const std::vector<Source>& sources() const { return sources_; }
    const Scene* scene(const Id& id) const;
    const Source* source(const Id& id) const;
    const Id& current() const { return current_; }
    bool setCurrent(const Id& id);

    // Scenes. Names are unique (any case); a taken or empty name gets a number ("Scene 2").
    Id addScene(const std::string& name);
    bool renameScene(const Id& id, const std::string& name);   // false if empty or taken by another
    Id duplicateScene(const Id& id);                            // "Gaming (copy)": the same sources, shared
    bool removeScene(const Id& id);                             // never the last one
    bool moveScene(const Id& id, int delta);                    // up (-1) or down (+1) the list
    std::string uniqueSceneName(const std::string& wanted) const;

    // Sources and items.
    Id addSource(SourceKind kind, const std::string& name, const std::string& settings = "{}");
    Id addItem(const Id& scene, const Id& source, const Transform& t = {});
    bool removeItem(const Id& scene, const Id& item);
    // Picture sources no scene shows any more (to stop capturing them). Sound sources are never
    // in this list: they're heard in every scene.
    std::vector<Id> unusedSources() const;
    void removeSource(const Id& id);   // and every item showing it
    bool renameSource(const Id& id, const std::string& name);   // false if empty or taken by another
    bool setSourceSettings(const Id& id, const std::string& settings);

    // Nesting: a Scene source shows another scene, as it is, inside this one.
    Id sceneSource(const Id& scene);                        // the source showing that scene (made if needed); "" if no such scene
    static Id nestedScene(const Source& s);                 // the scene a Scene source shows, "" for other kinds
    bool wouldLoop(const Id& into, const Id& nested) const; // showing `nested` inside `into` would show a scene inside itself
    // Copy an item (its own transform; the same source, shared).
    Id duplicateItem(const Id& scene, const Id& item);

    // Groups: items moved together into a scene of their own (in the "Groups" folder), shown in
    // their place by one item, so they move, resize and hide as one. Their placements are kept (a
    // group's scene is canvas-sized, and its item starts covering the canvas exactly).
    Id groupItems(const Id& scene, const std::vector<Id>& items, std::string& error);   // the group's item
    bool addToGroup(const Id& scene, const Id& groupItem, const Id& item, std::string& error);
    // The items back in the scene, placed where they showed. Not when the group is rotated, cropped
    // or mirrored (that can't be put back exactly): false with `error`.
    bool ungroup(const Id& scene, const Id& groupItem, std::string& error);
    bool isGroupItem(const Id& scene, const Id& item) const;

    const SceneItem* item(const Id& scene, const Id& item) const;
    bool setTransform(const Id& scene, const Id& item, const Transform& t);
    bool setItemVisible(const Id& scene, const Id& item, bool visible);
    bool setItemLocked(const Id& scene, const Id& item, bool locked);
    bool setItemBorder(const Id& scene, const Id& item, const border::Style& b);
    bool setItemKey(const Id& scene, const Id& item, const keying::Key& k);
    bool setItemPointer(const Id& scene, const Id& item, const pointer::Style& p);
    // `item` keeps its place relative to `target` (both in `scene`, both with a size set, not following each
    // other round in a circle): moving or resizing the target moves it; moving it itself updates where it
    // sits. False with `error` if it can't.
    bool followItem(const Id& scene, const Id& item, const Id& target, std::string& error);
    bool unfollow(const Id& scene, const Id& item);
    // Towards the top of the scene (+1, drawn later) or the bottom (-1); +100 / -100 to the very top / bottom.
    bool moveItem(const Id& scene, const Id& item, int delta);

    // Folders: a name ("" takes it out of its folder). Scenes in a folder are kept together in the
    // list, in the folder's place.
    bool setSceneFolder(const Id& scene, const std::string& folder);
    // Sound sources muted while the scene is live (0.11). Only sound sources; false if either isn't there.
    bool setSceneMute(const Id& scene, const Id& source, bool muted);

    // A scene as a file of its own: the scene, the scenes shown inside it, and the sources they show
    // (with their settings: files' paths, which display... never stream keys, which aren't in here).
    std::string exportScene(const Id& scene) const;
    // Adds an exported scene (and the scenes inside it) with new ids and names that don't clash;
    // placements are scaled if it was made for another canvas size. The new scene, or "" with `error`.
    Id importScene(const std::string& text, std::string& error, bool* scaled = nullptr);

    std::string toJson() const;
    // False (and the collection unchanged) if it isn't one; a newer version's file is read as far
    // as it's understood.
    bool fromJson(const std::string& json);
    std::uint64_t changes() const { return changes_; }

private:
    std::vector<Scene> scenes_;
    std::vector<Source> sources_;
    Id current_;
    std::uint64_t nextId_ = 1;
    std::uint64_t changes_ = 0;
    Id newId(char prefix);
    Scene* sceneMut(const Id& id);
    void placeFollowers(Scene& sc, const Id& target, int depth);   // items following `target` take their places
    static void remember(SceneItem& follower, const SceneItem& target);   // where it sits relative to the target now
};

}  // namespace ncap

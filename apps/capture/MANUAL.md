# NorthRay Capture: Development and Reference Manual

| | |
|---|---|
| Application | NorthRay Capture (`NorthRayCapture.exe`) |
| Version at the time of writing | 0.24.0 (`apps/capture/VERSION`) |
| Status | **In development**. Released as an early version. Recording and streaming are built but **not yet tried on real hardware or a real platform** |
| Source | `apps/capture/` (C++20; Direct3D 11, Media Foundation, WASAPI; UI in `libs/cjui`) |
| Architecture notes | `apps/capture/docs/ARCHITECTURE.md`: decisions (§0), systems, and one section per milestone or release (§8 to §69) |
| Release notes | `shared/metadata/releases/capture.json` |
| Plug-in SDK | `apps/capture/sdk/` (`northray_audio_plugin.h`, README, examples) |
| Manual last checked against code | 29 November 2026 |

Status labels used in this manual:
- **Implemented**: in the code and released.
- **Partial**: some of it is built; the rest is noted.
- **Planned**: agreed with the project director, not built.
- **Proposed**: suggested, not yet agreed.

---

## 1. Overview

**Purpose.** A livestreaming and recording app for Windows, built towards a real alternative to OBS Studio.

**Audience.** Streamers and creators: gaming, just chatting, art, writing, radio-style shows.

**Philosophy.**
- **Per-application audio.** Stream a game and your microphone while music and voice chat stay private.
- **Multistream from one encode.**
- **Light on older PCs.** The target machine class is an i7-3770K with a GTX 960.
- **GPU-only video path.** Textures never leave the GPU between capture, compose and encode.
- **Secrets stay safe.** Stream keys live only in Windows Credential Manager, and every log line is redacted.
- **No game hooking.** Capture never injects into games.
- **Honest status.** It never shows a stream as live unless it is.

**Where it sits.** One of the four suite apps. It reads Writing Studio's `summary.json` for writing overlays, shares the NorthRay media library (`%LOCALAPPDATA%\NorthRay\Library`), and can be opened on a scene by the Launcher.

## 2. Features

The full list is in `shared/metadata/apps/capture.json` (features) and the release notes. What follows is grouped.

### Implemented

- **Interface size** (0.21.3; since 0.21.4 the body only, the top bar and the bottom strip keeping their size): 50–200%, from Settings › Appearance (presets and a slider) or Ctrl with + / − / 0 and Ctrl with the wheel. "Also scale the bars along the top and side, menus and messages" (0.22.1, off by default) makes it cover the whole window. Kept on this PC (cjui).
- **Panels that follow the window** (0.22): when the panels under the preview can't each have about 230 points across (200 in compact layout), they go into rows, filled evenly in their order, and the panel area grows to give each row room (up to 70% of the space). Dividers show only in a single row; in rows, dragging a panel's title onto another swaps them.
**Video sources**
- A whole display: Desktop Duplication, with Windows Graphics Capture and a compatibility mode as fallbacks.
- One window, even when covered (WGC). It's found again when the program restarts.
- Cameras and capture cards (Media Foundation).
- Images, including animated GIFs.
- Text, colours, slideshows, a screen region.
- Video and sound files and playlists.
- Scenes inside scenes, and groups.
- A sync test source.

**Web pages** (+ › Web page…)
- A page by its address, or an HTML file on your PC (typed as a path or a file:/// address), for alerts, chat, widgets, countdowns. Only http, https and files are opened; anything else (javascript:, data: and the like) is refused.
- Drawn off screen at its own size (the canvas's size to start; Web page › Its own size…), with a see-through background: only what the page draws shows. A style (CSS) is added to every page that makes its background see-through and hides its scroll bars; **Its own style (CSS)…** replaces it, and **Reset to the see-through style** brings it back.
- Right-click › **Web page**: Refresh the page; Change the address…; Frame rate (15, 30 or 60 a second); Zoom (50% to 200%); Load again when its scene goes live (for alerts and countdowns); Pause while no shown scene has it.
- **Sound**: plays on your speakers like any program (so Desktop audio hears it); Muted; or, on Windows 11, **its own channel in the mixer** (its volume, mute, tracks and filters, like a file's). In its own channel it still plays on the speakers too, so leave it out of Desktop audio, or it's heard twice.
- The page can't open new windows, show alert boxes or a right-click menu. If it stops responding, it's loaded again.
- Pages from one site share their cookies and sign-ins (`web\<site>` in Capture's folder); pages from different sites don't.
- **Send to Capture**: `NorthRayCapture.exe --add-web <address> [--name <name>] [--size <width>x<height>]` (from NorthRay Browser once it has the button, or anything else). Capture starts if it isn't running, and asks before adding the page to the current scene.
- Needs the Microsoft Edge WebView2 runtime (part of Windows 11; Windows 10 gets it from Microsoft) and Windows 10 version 1903 or later. Without them, the source says what's missing.
- Not yet run on Windows: Wine has neither WebView2 nor Windows Graphics Capture. Checked: the settings, the address checks and Send to Capture (unit tests), the menus, the question and the source being added at the size asked for (in Wine).
- Not yet: clicking into or typing on a page (to sign in to a chat, for example). Until then, a page that needs a sign-in can't be signed in to from Capture.

**Preview and editing**
- Drag, resize, crop (Alt), snapping, rotate, mirror, nudge.
- Exact position, size, rotation and opacity.
- Undo.
- Studio Mode (Preview and Program).
- **Colour correction** for cameras, capture cards, pictures and videos: right-click an item › **Colour correction…** opens an editor in place of the panels.
  - Brightness, contrast, saturation, warmth, tint and mid-tones, with an on switch and Reset.
  - Quick fixes: a dim room, too bright, too blue (cold light), too orange (warm bulbs), washed out, natural, warm and cosy, film, black and white.
  - Looks (warm, cool, vivid, soft, film, black and white, sepia, night) with a strength.
  - Shown live; done on the graphics card after any green-screen key. It belongs to the source, so it's the same in every scene. Clicking another item in the preview switches the editor to it.
  - Checked in Wine on a colour source (the picture changes, settings survive a restart); not yet tried with a real camera.
- **A camera's background without a green screen**: right-click a camera › **Background**: **Keep it**, **Blur it** (light, medium or strong) or **Make it see-through** (only you show, over whatever is under the camera in the scene: an image, a video, a design). **Sharp, soft or softer edge** sets how gradually you fade into the background.
  - Capture finds you in the picture itself, on the processor, up to 20 times a second, with Google's MediaPipe Selfie Segmenter (Apache 2.0, shipped inside Capture; nothing is sent anywhere). The blur and the cut-out are done on the graphics card. It belongs to the camera, so it's the same in every scene, and changing it doesn't reopen the camera.
  - It works best with one person, facing the camera, with some light on them. Hair and fast hand movements can show a soft or slightly late edge.
- **Auto-framing**: right-click a camera › **Auto-framing** › **Follow me**: the picture zooms in on your head and shoulders and glides after you as you move (small shifts are ignored, so it holds still while you settle). **A little closer**, **Closer** or **Very close**. If nobody is found for two seconds it eases back out to the whole picture. It works with or without a background effect.
- Background and auto-framing were checked in Wine with a drawn test figure (`NORTHRAY_TEST_CAMERA=1`, since Wine has no camera); the model's results were checked against TensorFlow Lite's. Not yet tried with a real camera and a real person.
- Transitions: cut, fade, slide, swipe, luma wipe, stinger, custom shader, aurora sweep.

**Scenes**
- Folders, export and import, Ctrl+1 to Ctrl+9.
- Profiles and scene collections.
- **Import scenes from OBS Studio** (Scenes menu): choose an OBS scene collection (.json; the dialog opens in OBS's scenes folder). It becomes a new collection named "… (from OBS)" with OBS's canvas size (from its profile); the others aren't touched.
  - Scenes in OBS's order, groups (as a scene in a Groups folder), nested scenes, and each item's position, size, crop, rotation, flips and bounds.
  - Displays, windows (game captures become window captures), cameras, images, slideshows, media files, text, colours, and web pages with their size, style, frame rate and sound settings.
  - Sound sources with their volume, mute and tracks; filters Capture has (gain, noise gate and suppression, compressor, limiter, expander, colour and chroma key, colour correction, crop).
  - When it finishes, a list of what didn't come across and why. Stream keys stay in OBS.
  - An item whose size isn't known yet (a window not open, a camera not plugged in) is placed when it first appears.
  - Unit-tested on an OBS collection and checked in Wine; not yet tried with real OBS files from a Windows PC.
- **Back up everything to one file** (Scenes menu): a .zip in Documents with the scene collections, profiles, settings, designs, themes, the brand kit and your details, and optionally the library (it asks, with its size). Stream keys aren't in it.
  - **Restore from a backup…** checks the file, then restarts Capture to put it in place. What it replaces goes to a "Before restore" folder beside the settings; if anything fails, it's put back. Paths from the old PC's NorthRay folder are moved to this one.
  - Programs (.exe, .dll, scripts) are never taken from a backup. Plug-ins aren't in it.
  - Unit-tested, and backed up, restored and restarted in Wine.
- Scene layouts: **+ on the Scenes panel** opens the gallery of 80 layouts (0.27), 40 with chat and 40 without, 5–7 of each for gaming, just chatting, art, writing, music and radio, talk shows and watch-alongs, and breaks (Starting soon, Be right back, Ending).
  - Each layout is pictured in your theme: its designs drawn small with sample details where yours aren't set, your screen and camera as stand-ins.
  - Filter by the kind of stream and by with or without chat, or search. Click a layout for a big preview with what's in it, then **Add this scene**; or double-click it. **An empty scene…** is at the top.
  - Every layout shows what's playing, only while music plays, and nothing in a layout covers the chat or what's playing (checked by the tests for all 80).
  - Built and cross-compiled; the gallery hasn't been seen on Windows yet.

**Audio**
- Microphones and inputs; desktop audio (loopback).
- On Windows 11, **one program's sound on its own** (process loopback).
- Mixer with meters, faders and mute.
- Filters: gain, gate, noise suppression, expander, compressor, limiter, EQ, balance, delay, plus presets.
- Voice effects: reverb, pitch shift, radio voice.

**Routing**
- Each source can go to the stream, recording tracks 1 to 6 and the monitor, independently.
- Each destination can have its own mix.
- A second audio output.
- Warnings when private audio would leak through desktop audio, or when sound would feed back.
- 10-second test clips.

**Optional audio plug-ins** (documented C interface)
- Off until the user switches each one on, after seeing its SHA-256 and signature.
- Switched off again if the file changes.

**Recording**
- MKV with hardware H.264 (NVIDIA, AMD or Intel through Media Foundation) or Windows' software encoder, and up to 6 AAC tracks.
- Stays playable after a crash.
- An MP4 copy made by remuxing, not re-encoding, with markers as chapters.
- Time-lapse.
- **Replay buffer** (Controls): while it's on, the last 15 s to 5 min (Settings › Streaming › Replay length; 30 s to start) are kept in memory, encoded like a recording with the same tracks. **Save replay** (or its hotkey) writes them as "<profile> <date> replay.mkv" beside the recordings, with an MP4 copy when recordings get one; the buffer carries on meanwhile. The settings page shows about how much memory it takes. **Replay buffer while live** starts and stops it with the stream. The ■ button beside Save replay turns it off.
  - The buffer is unit-tested (it keeps the length from a keyframe, sound from the same moment, a memory cap, the MKV it writes). It hasn't run with a real encoder yet: Wine has none.

**Vertical canvas** (Settings › Video › Vertical canvas: Off, 1080 × 1920 or 720 × 1280)
- A second, portrait picture made from the same scenes at the same time, for Shorts, Reels and other portrait platforms. Nothing extra is composed while nothing uses it.
- **Main | Vertical** under the preview switches which canvas you see and lay out (not in studio mode, where the preview shows the main canvas).
- Every item starts out fitted to the vertical canvas's width and centred. Move, resize, crop or rotate it while Vertical is showing and only its vertical place changes; the main layout isn't touched. Scenes inside scenes and groups are laid out the same way inside.
- Right-click an item › **Vertical canvas**: **Hide it on the vertical canvas**; **Follow the main layout again** (back to fitted and centred).
- Each destination chooses **Canvas: Main or Vertical** (Settings › Streaming). One destination can take the vertical picture while the others take the main one; each canvas and bitrate is its own encode.
- **Record the vertical canvas too** (Settings › Recording) records it to its own file, "… vertical.mkv", beside the main recording (not with time-lapse).
- The vertical canvas cuts between scenes, without the transition. Drawing on the stream shows only on the main canvas, and Follow another item moves an item only there.
- Checked in Wine (the switch, laying out, hiding and following again, the destination's choice, settings saved); a vertical stream or recording hasn't run yet, since Wine has no H.264 encoder.

**Drawing on the stream** (Controls › Draw on the stream, or a hotkey)
- Draw over the preview with the mouse or a pen; it's the top layer of what goes out, so viewers and recordings see it.
- A bar under the preview: Pen, Highlighter (see-through), Arrow, Box; six colours; four sizes (in proportion to the canvas); Stays on or fades after 3, 5 or 10 s; Undo (Ctrl+Z), Clear, Done (Esc).
- What's drawn stays when drawing stops, until Clear (also in Controls, or a hotkey). It isn't saved when Capture closes.
- In studio mode it's on the program, and shown on the preview where it's drawn.
- Checked in Wine (each tool, colours, sizes, undo, fading, the settings remembered); not yet on Windows.

**Streaming**
- Twitch, YouTube, Kick, or custom RTMP/RTMPS (SChannel TLS, certificate checked).
- Automatic reconnection.
- **Multistreaming** to up to 6 destinations. Destinations at the same bitrate and canvas share one encode, and each has its own buffer and status.
- Keys in Credential Manager.
- Stream reports.
- Record while streaming.
- Go live at a set time.
- A Do not disturb reminder.

**Designs and overlays**
- An overlay designer: text, shapes, pictures, gradients, effects, animations, layers, snapping, align and distribute, groups.
- Templates: Starting soon, Be right back, Ending, lower third, facecam frame, panels.
- Timers.
- QR codes.
- Icons. These are general ones; official social logos are deliberately not drawn as imitations.
- A brand kit.
- Your symbols from NorthRay Glyph (0.23): each set is a font the designer's text can use, picked up a moment after Glyph saves. Choose the set's font for a text and paste a symbol copied in Glyph. Built and cross-compiled, not yet run on Windows.
- **Themes:**
  - Nine built in: NorthRay aurora, Bookish, Dark fantasy, Sci-fi, Cosy, Minimal (charcoal and white), Radio, Steampunk.
  - Your own themes, made by copying a built-in one.
  - One switch restyles the whole stream.
  - **The book's world colour** (a switch per theme in Themes): while you write a book in Writing Studio, its world's colour becomes the theme's main colour, colours its edges and frames, and leads the skies, pulses and waves that follow the theme. A deep colour is lightened (or a pale one darkened) only as far as it needs to read, keeping its richness. The **Subtle to Strong** slider under the switch sets how far the theme goes towards it (main colour first, then edges and frames). Built and tested in the core; not yet seen on Windows.
- Export as PNG (**Save as PNG**), or the entrance as an animation (**Save animation…**): an **Animated GIF** to post or share (at most 800 wide), or a **WebM video** at full size, 30 frames a second, that keeps the see-through parts, for putting over other video in an editor or another program. Both play the entrances, then hold the finished look for a moment, and go to Pictures › NorthRay Capture. The WebM is made in the background, so you can keep working; Capture says when it's saved.
  - WebM uses Google's VP9 encoder (libvpx, BSD licence), which comes with Capture. Checked in the test setup: the files play in ffmpeg and in Chromium with their see-through parts. Not yet tried in a video editor on Windows.
- Camera border maker; green screen.

**Live elements**
- Read-only Twitch chat (no sign-in) in designs and in a Chat panel.
- Now playing.
- A music folder with auto-duck.
- Media keys (0.28): your keyboard's or headset's play/pause, next and previous keys play, pause and skip the music in Capture (every music source running: media whose files are all sound) while Capture is open, wherever the focus is. Previous goes back a track, or to the start of this one after 3 seconds. Settings › Hotkeys › Media keys control Capture's music turns it off, so another player gets the keys. Built and cross-compiled; not yet tried on Windows.
- Music by genre (0.27): a music source whose tracks come in more than one genre has **Genres** in its menu (tick which play, or **Every genre**) and **Add a genre as its own music**, so each scene can carry its own. A track's genre is its mood for the free music, otherwise the folder it's in. With no genre ticked the music is silent.
- Free music for streams: **Sources › Free music for streams…** downloads 181 tracks made for streaming (about 10 hours, about 20 in each genre) into your NorthRay library (Music › NorthRay free music, in folders by mood: Lo-fi and chill, Calm and ambient, Upbeat, Funk and jazz, Game and retro, Classical, Fantasy and medieval, Cinematic and epic, Mysterious) and adds them as a music source with auto-duck. Choosing it again brings that source up to date (new tracks, each with its genre) rather than adding another.
  - Every track is free to use on streams and in videos. 57 are CC0 by Holizna: no credit needed. 124 are CC BY 4.0 by Kevin MacLeod (incompetech.com): you must credit him. The classical pieces are his own recordings of public-domain works (Satie, Bach, Pachelbel, Grieg, Saint-Saëns).
  - Capture writes **NorthRay free music - credits.txt** to the library with every credit, CC BY tracks first. Paste it into your stream's or video's description.
  - In the library, the tags *cc by (credit)* and *no credit needed* tell the two apart.
  - Each file is checked (size and checksum) before it's kept. Choosing the item again only downloads what's missing, so tracks added to the collection later arrive the same way. Capture says how many tracks and megabytes before it starts.
  - Downloaded from the NorthRay repository's `music` branch on GitHub (since 0.28.1; the website before); nothing is sent but the request for the files. The first 30 were downloaded on Windows by the director (29 Nov); the larger collection was checked against the published catalogue, not yet downloaded on Windows.
- A soundboard with 12 starter sounds made by NorthRay.
- Animated GPU backgrounds: Aurora sky, pulse and wave, with a design per theme.

**On your screen while live** (0.28, Settings › Streaming)
- **Chat on my screen** and **Me on my screen**: your chat (drawn like the chat box in your theme, on cards so it reads over anything) and your camera (the first camera in the collection, filling its window) in small always-on-top windows while you stream or record.
- Only you see them. Clicks go straight through to your game or app, and they're kept out of screen capture (Windows 10 version 2004 or later), so they're never in the stream, even when Capture captures your whole screen. On older Windows, Capture says so: capture a window instead, or turn them off.
- **Arrange…** shows both at once with a teal frame so you can drag them where you want and size them by the bottom-right corner; **Done** locks them there (remembered). **See-through**: Half, A little, Barely or Solid.
- Built and cross-compiled; not yet tried on Windows. Worth checking there: that they really are missing from the stream and recordings.

**Writing Studio link** (one way: Studio writes, Capture reads)
- A Writing card with toggleable parts: book, chapter, word progress, viewpoint, cast (scrolling), sprint timer, celebration, stream words.
  - When the cast doesn't fit, its row scrolls. The graphics card moves it on every frame at the stream's frame rate (0.25.1); the rest of the card is redrawn only when something on it changes. Built and cross-compiled; not yet measured on Windows.
- A spoiler-safe switch.
- Scene automation by Writing Studio's workspace.
- Chapter markers.

**Other**
- Automation: switch scenes when a program opens or closes.
- Global hotkeys. A Stream Deck can also press them through its built-in Hotkey action.
- **NorthRay's Stream Deck plug-in**: keys for a scene, start or stop streaming, start or stop recording, mute a sound source, save a replay, add a marker, draw on the stream, Be right back, play a sound, show or hide a source, and Transition. Keys light up to show what's on: the live scene, streaming, recording, muted, drawing, Be right back. To set it up, turn on **Settings › Hotkeys › Stream Deck and other apps on this PC**, then press **Install the Stream Deck plug-in…** there (the Stream Deck app asks before it adds it) and drag the keys from the NorthRay Capture group. A key that chooses a scene, sound source, sound or source lists Capture's own names in its settings. A key flashes a warning when Capture isn't running, the setting is off, or what it names isn't there.
  - The connection is off until you turn it on, only accepts programs run by you on this PC (nothing from the network), and needs no sign-in. The plug-in is plain JavaScript run by the Stream Deck app itself, with nothing downloaded.
  - Checked with automatic tests against a stand-in Stream Deck app and a stand-in Capture, and Capture's side in the test setup; **not yet tried with a real Stream Deck**.
- Setup wizard with a Twitch bandwidth test.
- Pre-live checklist.
- Pointer and click highlight.
- Notes panel with a teleprompter.
- A view of what each destination receives.
- The NorthRay library: folders, tags, search, template packs.
- Workspace layouts.
- Low-resource mode.
- Calm controls (0.21.1); website link (0.21.2).

### Not yet verified (built, but not run for real)

- **Interface size (0.172) and panels in rows (0.22):** built and cross-compiled (the row rule is unit-tested), not yet run on Windows (Wine would not start in the build environment).
**Recording with a real hardware encoder.** Checked only as far as the file format, against ffmpeg (`tools/check-mkv.sh`, `capture_mkv_check`).

**Streaming and multistreaming against real platforms.** Checked against a local test server (`tools/check-rtmp.sh`, `capture_rtmp_check`, `tools/check-destinations.sh`).

**Anything needing real devices or Windows 11 features**, which Wine can't provide:
- Process-loopback audio.
- Cameras.
- WGC, and so web page sources (Wine has no WebView2 either).
- Hardware encoders.
- Hotkeys under real games.

**Performance against OBS** (Milestone 12): dropped on 17 Dec 2026; the director finds Capture's performance fine.

### Parked or decided against

- **Signing in to Twitch and YouTube** (OAuth, PKCE, device flow): built, then taken out of the app in 0.7.0. The director chose pasted stream keys. `core/oauth` is still built and tested; `src/output/accounts.cpp` and `http.cpp` are not linked into the app. `oauth-clients.json` holds **empty** client IDs on purpose.
- **Virtual camera:** "not planned" (0.11.0); the placeholder was removed.
- **Live captions; a live bitrate graph; TikTok:** answered "No" on 18 Nov.
- **Game-capture hooking:** not done, by decision. It would need a separate discussion first.

### Planned (from the director's answers; not in the release notes yet)


### Known limitations

- Windows 10 build 20348+ or Windows 11 is needed for per-program audio.
- Screen readers (0.29): Capture's own controls have names (through cjui's UI Automation), but this has only been checked with a diagnostic dump in Wine, not with Narrator or NVDA. The preview's items, the designer's canvas and right-click menus beyond their words aren't described yet.
- Chat is Twitch-only and read-only.

## 3. Interface and user experience

- **Layout:** a docked workspace with panels that can be resized, rearranged, hidden and saved as layouts:
  - Scenes, sources, preview (and program in Studio Mode), mixer, controls (Start streaming, Start recording, a big live timer), chat, notes.
  - A compact layout for laptops.
  - The NorthRay night-sky top area, with the caption buttons.
- **Principles:**
  - Honest status: a red LIVE outline only when live, and plain-words reasons for late frames.
  - Tooltips with shortcuts.
  - Undo.
  - A grouped + menu (Video, Sound, Designs, Backgrounds).
- **Workflows:** first-run wizard; build scenes from templates; route audio; test with clips; go live (with checklist); record; review the stream report.
- **Accessibility:** keyboard access, focus rings, contrast per the suite palette; screen readers find the controls by name (UI Automation from cjui, 0.29).

## 4. Technical documentation

| Item | Detail |
|---|---|
| Language | C++20 |
| UI | `libs/cjui` (chosen over Qt 6 on 14 Nov 2026) |
| Video | Direct3D 11, one device shared by capture, compose and encode. Preview through a DXGI swap chain child window |
| Capture APIs | Desktop Duplication, Windows.Graphics.Capture, Media Foundation source reader |
| Audio | WASAPI shared mode (event-driven), loopback, process loopback |
| Encoding | Media Foundation transforms: hardware H.264/HEVC through NVENC, AMF or Quick Sync, the software H.264 MFT, and the AAC MFT |
| Muxing | Capture's own FLV (RTMP), fragmented MP4 and MKV writers |
| Network | Capture's own RTMP client over Winsock; RTMPS through SChannel |
| Secrets | Credential Manager, targets `NorthRayCapture/<destination id>` |
| Third-party | QR Code generator (Project Nayuki, MIT), vendored in `libs/third_party/qrcodegen` |

**Structure**

`core/` (`ncap/*.hpp`) is portable and unit-tested:

| Area | Modules |
|---|---|
| Audio | `audio`, `dsp`, `routing`, `soundboard`, `plugins` |
| Scenes and layout | `scenes`, `placement`, `transition`, `scene_templates` |
| Designs and visuals | `design` (with themes), `border`, `keying`, `colour`, `aurora_sky`, `visualiser`, `gif`, `pointer`, `pointer_style` |
| Containers and network | `mkv`, `mp4`, `rtmp`, `chat` |
| Setup and running | `live`, `wizard`, `checklist`, `hotkeys`, `automation`, `profiles` |
| Other | `media`, `diag`, `oauth`, `sourceutil` |

`src/`:

| Folder or file | Contents |
|---|---|
| `audio/` | Device capture, mixer, plug-in host, soundboard player |
| `video/` | GPU, engine, sources, WGC, design rendering, media sources |
| `encode/` | Audio and video encoders |
| `output/` | Recorder, streamer, destinations, credentials, Twitch chat, MP4 copy; `accounts` and `http` are parked |
| `capture_*.cpp` | One file per feature: designer, library, themes, wizard, automation, hotkeys, record, stream, and so on |
| `log.*` | Redacted, size-capped daily logs |
| `settings.*` | Settings |
| `main.cpp` | Start-up; `--collection`/`--scene` |

**Data storage**

`%LOCALAPPDATA%\NorthRay\Capture\`:

| Path | Contents |
|---|---|
| `settings.json` | App settings |
| `profiles\<name>.json` | Encoding, outputs, routing |
| `scenes\<collection>.json` | Scene collections |
| `layouts\<name>.json` | Saved workspace layouts |
| `logs\capture-YYYY-MM-DD.log` | Daily logs |
| `oauth-clients.json` | Optional override; empty by default |
| `web\<site>\` | Each site's browser data for web page sources (cookies, sign-ins) |

Elsewhere:

| Path | Contents |
|---|---|
| `%LOCALAPPDATA%\NorthRay\Library\` | The shared media library |
| `%LOCALAPPDATA%\NorthRay\profile.json` | Shared details that templates fill in (socials and the like) |
| The Videos folder | Recordings, by default |
| `Pictures\NorthRay Capture` | Saved pictures |

**Environment variable:** `NORTHRAY_CHAT_TEST_URL` points the chat reader at a test server. It is for development only.

**External integrations**
- RTMP and RTMPS ingest servers (Twitch, YouTube, Kick, custom).
- Twitch chat (read-only, over Twitch's chat WebSocket `wss://irc-ws.chat.twitch.tv`, no sign-in).
- Writing Studio's `summary.json`.
- The Launcher's command line.
- `--add-web <address> [--name <name>] [--size <w>x<h>]` on Capture's command line: Send to Capture. A running Capture gets it as a WM_COPYDATA message (`kAddWebMessage`) and asks before adding.
- The Microsoft Edge WebView2 runtime, for web page sources (WebView2Loader.dll ships beside Capture).
- The control pipe `\\.\pipe\NorthRayCapture.control` (off by default; Settings › Hotkeys): lines of JSON for NorthRay's Stream Deck plug-in and other programs of the same Windows user. The plug-in, `NorthRay-Capture.streamDeckPlugin`, ships beside Capture. Protocol in `core/include/ncap/control.hpp`; the plug-in's source in `apps/capture/streamdeck/`.

## 5. Development

**Status:** in development, at milestone level 10+ of the brief's 14.

| Milestone | Release | Content |
|---|---|---|
| 1 | | Foundation |
| 2 | 0.2 | Video capture |
| 3 | 0.3 | Audio |
| 4 | 0.4 | Routing |
| 5 | 0.5 | Recording |
| 6 | 0.6 | Streaming |
| 7 | 0.7 | Multistreaming |
| 8 | 0.8.x | Transitions and Studio Mode, sources, folders, media |
| 9 | 0.9.x | Audio filters, routing, plug-ins |
| 10 | 0.10.x | Overlays, brand kit, chat, wizard, many extras |

After milestone 10:
- 0.11 to 0.13: stream extras and the Writing Studio link.
- 0.14 to 0.18: designer, effects, pictures, the two looks.
- 0.19: open on a scene from the Launcher.
- 0.20: the Writing card.
- 0.21: themes.

**Milestones 11 to 14** from the original brief aren't recorded, and the director doesn't have them (26 Nov 2026). The architecture document names only Milestone 12 (performance against OBS) and 14 (release). Define the next milestones from the outstanding list below.

**Outstanding**
- Real-hardware verification of recording and streaming. This is the top priority before calling it stable.
- The planned list above.
- Performance measurement.
- UI Automation.

**Priorities** (the director, 15 Nov): first, the overlay designer and templates; second, the setup wizard and profiles. Both are now built.

## 6. Maintenance

**Run:** `NorthRayCapture-Setup`, or `build/windows/apps/capture/NorthRayCapture.exe [--collection <name> --scene <name>]`.

**Build:** `tools/build-windows.sh`. The capture check tools build when enabled in `apps/capture/CMakeLists.txt`.

**Test**
- `capturecore_tests`: 45,641 checks, all passing on 26 Nov 2026.
- Format checks: `tools/check-mkv.sh` (MKV against ffmpeg), `tools/check-rtmp.sh` (against a local RTMP server), `tools/check-destinations.sh` (multistream), `tools/check-accounts.sh` with `tools/accounts-mock.py` (the parked OAuth code).
- Also `capture_mp4_copy_check` and `capture_design_render_check`.

**Troubleshooting**
- Check `logs\capture-<date>.log` first. Keys and tokens are redacted.
- No per-program audio: needs Windows 11 or 10 build 20348+.
- Black window capture: try a display source with Desktop Duplication.
- An encoder isn't offered: only encoders Windows reports are listed.
- A stream doesn't start: check the key (stored in Credential Manager) and that the server's certificate is valid.
  - "The server hung up when it was given the stream key": the platform doesn't accept the key. Paste it again from the platform's dashboard (Twitch's start with `live_`). On YouTube, check live streaming is turned on for the channel; YouTube makes a new channel wait 24 hours. This stops on the first try instead of retrying, but a stream that was live and drops still reconnects.
  - "…before the stream key was sent": the server address is wrong.
  - Keys are cleaned of spaces and invisible characters when saved and when used; the log notes when that happened, never the key.

**Implementation notes**
- Never log a stream key or token. All logging goes through `redact()`.
- Plug-ins are never enabled automatically.
- A request from the Launcher to open on a scene never changes the scene while Capture is recording or streaming.

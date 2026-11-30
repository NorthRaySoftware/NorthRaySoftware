# NorthRay Decision Log

Important decisions, newest first. Each links to its source. The director's own request and answer documents are kept word for word in the archive's `07_Decision_Logs/director_requests_and_answers/` and in the Claude project (`claude/*.md`). The architecture documents record the technical decisions in full.

## Suite-wide

| Date | Decision | Source |
|---|---|---|
| 30 Nov 2026 | **Examples never come from a user's library.** The manuals and the apps' own templates, hints and placeholders use the demo library's invented world (`studio_seed_demo`) or generic examples | The director, 30 Nov |
| 26 Nov 2026 | **Interface zoom changes only what's between the bars**: top bars, side rails, toolbars, menus and message boxes keep their size (the director, after 0.172) | The director, 26 Nov |
| 26 Nov 2026 | **Interface zoom in cjui, for every app** (50–200%, kept per app on each PC). Keys "nearest wins": Ctrl +/−/0 and Ctrl+wheel zoom the interface except over something with its own zoom; in the Browser Ctrl+Alt +/−/0 (Ctrl +/− stay the web page's). Phase 2 ships as 2a engine (0.172), 2b writing page zoom, 2c responsive layouts | `studio-combined-request-2026-11-26.md` |
| 26 Nov 2026 | **Legal owner and operator: CJ Philip.** The developer line stays "Developed by the NorthRay Software project" | The director's answers after the archive |
| 26 Nov 2026 | **SkillSwap abandoned** (not coming back); its broken build option removed | The director's answers after the archive |
| 26 Nov 2026 | **Windows only.** macOS and Linux versions aren't a goal, so the suite stays on Win32/Direct2D | The director's answers after the archive |
| 26 Nov 2026 | Code signing: undecided. Capture milestones 11–14: unknown, to be defined afresh | The director's answers after the archive |
| 26 Nov 2026 | Long question boxes scroll inside the box and always fit the screen. This applies to every app through cjui | Suite 0.169.0; `docs/studio/ARCHITECTURE.md` §0.93 |
| 23 Nov 2026 | Calm controls for every app: one button style with icons, WCAG AA faint text, a deeper light-theme green | Suite 0.140; Browser 0.9.1, Files 0.9.1, Capture 0.21.1 |
| 23 Nov 2026 | Every app links to NorthRay's website | Suite 0.141 |
| 22 Nov 2026 | **Remove the community and radio apps and every mention of them.** NorthRay holds NorthRay apps only | `claude/studio-requests-2026-11-22.md` item 9; commit `638652c` |
| 22 Nov 2026 | Every app release bumps the suite `VERSION`, because installers carry the suite version, which the Launcher compares | `docs/studio/ARCHITECTURE.md` §0.62 |
| 15 Nov 2026 | The Launcher holds NorthRay apps only, plus the Today strip | Launcher 0.59; `northray-feature-questions-2026-11.md` |
| 14 Nov 2026 | The roadmap's ten-question decisions per app | `docs/ROADMAP-2026-11.md` |
| 14 Nov 2026 | The apps draw their own window frames; the Launcher runs in the tray | `docs/ARCHITECTURE.md` (0.19.0) |
| 13 Nov 2026 | **Identity:** "Developed by the NorthRay Software project". No invented people or history. No subscriptions, ads or mandatory accounts at launch | `docs/ARCHITECTURE.md`; `README.md` |
| 13 Nov 2026 | SkillSwap postponed (abandoned 26 Nov) | `shared/metadata/postponed/README.md` |
| 13 Nov 2026 | The NorthRay look (night sky and aurora) | `docs/ARCHITECTURE.md` (0.17.0) |
| 12 Nov 2026 | **Native Win32 + Direct2D**, not Qt, WinUI or Electron (confirmed 26 Nov: Windows only) | `docs/ARCHITECTURE.md` "UI framework" |
| Standing | No menu bars, no scroll bars, no status bars. No fake functionality. Secrets only in Credential Manager. No telemetry. No AI-generated artwork. NorthRay independence from the director's personal works | Project instructions |

## Writing Studio

| Date | Decision | Source |
|---|---|---|
| 28 Nov | Viewpoint scene breaks: a break takes the viewpoint's symbol, or the mark chosen on their page; a scene can set its own viewpoint on its break, else the chapter's; off per book until Typesetting turns it on. Scenes can be named (in Writing and Planning). | `studio-glyph-request-2026-11-28.md` |
| 29 Nov | Drawing 0.1 (built): a picture changed in Drawing goes into Artwork as a new picture (chapters keep the old one until changed), as studiocore can't swap an Artwork item's file; the layers are kept per picture in the setting `drawing:art:<id>`. Pins aren't part of Drawing's undo. Writing Studio reloads the library when another app writes it (`data_version`) | `apps/drawing/docs/ARCHITECTURE.md` |
| 29 Nov | Conlang 0.1.1: all eight feedback points in one release, before Drawing (the director's choice) | `apps/conlang/docs/ARCHITECTURE.md` |
| 29 Nov | Conlang 0.1 (built): no recordings are bundled until the openly licensed set can be fetched and credited; until then a sound plays only the writer's own. Conlang never creates a library or rotates Writing Studio's backups, and reads each language fresh before changing it, so the two apps can edit at once | `apps/conlang/docs/ARCHITECTURE.md` |
| 29 Nov | NorthRay Drawing (14 points): after Conlang 0.1. Drawing 0.1 = the core (layers, brushes, vector and raster, selections, undo, timelapse) plus map mode; 0.2 character sheets and reference boards; 0.3 covers, interior art, proofing, DPI warnings. It shares Writing Studio's cover designer, the bible's maps and pins and the Artwork library rather than duplicating them. The director's PC has a touch screen and no pen: touch drawing works; pen pressure is built on Windows' pointer input and untested until a pen is available | `drawing-conlang-plans-2026-11-29.md` |
| 29 Nov | NorthRay Conlang (20 points): stars first (0.1: sounds, syllable rules, spellings, pronunciation guides, word generator, inflection tables, sound changes, sync with Writing Studio); languages stay in the Writing Studio library, opened by Conlang; IPA audio from openly licensed recordings, CC BY-SA allowed for audio only (credited), each replaceable by the writer's own recording | `drawing-conlang-plans-2026-11-29.md` |
| 29 Nov | Glyph 0.3: when a symbol books use changes, ask once, with published books ticked to keep the old version; short codes both ways (a list after ":" and a whole ":name:"); a set's world chosen in Glyph | `glyph-making-symbols-2026-11-29.md` |
| 29 Nov | Glyph's "Making symbols" (16 points) in three releases: 0.2 points 1–9 and 16, 0.3 points 10–14, made-up alphabets after; scans traced and kept as a guide; books keep their own copy of symbols; colour symbols later | `glyph-making-symbols-2026-11-29.md` |
| 29 Nov | Viewpoint marks in Writing: an Aa option independent of print (following Typesetting by default); the book's own mark when a viewpoint has none | `studio-outstanding-requests-2026-11-29.md` |
| 28 Nov | NorthRay Glyph: symbols first, fonts later; named NorthRay Glyph; it syncs to every relevant app by itself (a shared folder the apps watch) | `studio-glyph-request-2026-11-28.md` |
| 26 Nov | Combined request: phase 1 fixes (0.94); the bible and plan as Markdown that imports back exactly (0.95, computed parts off by default); a DOCX export of the manuscript to be added for phases 4 and 5 | `studio-combined-request-2026-11-26.md` |
| 26 Nov | Chapter header pictures (0.89), a chapter's own page in Planning (0.90), scene-break pictures and print checks (0.91), openings in Writing (0.92) | `studio-chapter-headers-*`, `studio-chapter-page-request-2026-11-26.md` |
| 26 Nov | More visual, less text: icons, kind symbols, portraits, the year wheel and strip, status rings; speed work | `studio-visual-requests-2026-11-26.md` |
| 26 Nov | Ages from the calendar; Checks for ages, time gaps and capitals; plans that round-trip; chapter dates in typeset books | `studio-requests-2026-11-26.md`, `studio-ages-answers-2026-11-26.md` |
| 23 Nov | Book types and sub-books; a calendar maker with month 0; plans in the shared bible | `studio-series-calendar-plans-answers-2026-11-23.md` |
| 23 Nov | Excerpts in the shared bible, chosen from Planning's Who's there | `studio-bible-excerpts-answers-2026-11-23.md` |
| 23 Nov | Second UI/UX redesign: no left sidebars (tabs plus a tools menu), editing in place, book pages with tabs, warm paper and cards | `studio-uiux-pass2-answers-2026-11-23.md` |
| 23 Nov | First UI/UX pass: side rail, top-bar search, calm buttons, undo instead of asking | `studio-uiux-answers-2026-11-23.md` |
| 22 Nov | Sync a world with the writer's own GitHub repository (a pasted token, automatic, everything) | §0.61 |
| 21 Nov | Import improvements: plans fill existing chapters; pictures, renames, merges and removals in imports; notes per book | `studio-import-family-requests-2026-11-21.md` |
| 15 Nov | **No AI at all.** Checks are rule-based. Priorities: worldbuilding, then editing tools | `northray-feature-questions-2026-11.md` |
| 14 Nov | World bible round 2: clean-up, templates, families, maps, checks, glossary, magic, spoilers, sharing | `docs/studio/BIBLE-ROADMAP.md` |
| 13 Nov | Stack and engine: one layout engine (HarfBuzz, FreeType, Knuth–Plass) for preview and PDF; SQLite library; ProseMirror in WebView2; permissive licences only; IngramSpark's PDF/X-1a rules | `docs/studio/ARCHITECTURE.md` "Decisions" |

## Capture

| Date | Decision | Source |
|---|---|---|
| 22–23 Nov | One Writing card with toggles; nine themes as full design sets; one switch restyles the whole stream | `capture-writing-overlay-themes-answers-2026-11-22.md`; §67 |
| 20 Nov | Writing Studio link: one way, Studio to Capture; a spoiler-safe switch; sprint overlay; templates | `studio-capture-answers-2026-11-20.md` |
| 20 Nov | Overlay polish: aurora and bookish looks; designer editing | `capture-overlay-polish-answers-2026-11-20.md` |
| 18 Nov | 200 yes/no answers. No virtual camera, no live captions, no TikTok, no live bitrate graph | `northray-answers-2026-11-18.md` |
| 15 Nov | Priorities: overlay designer and templates, then wizard and profiles. Twitch chat read-only, no alerts, no guests | `northray-feature-questions-2026-11.md` |
| 14 Nov | **Pasted stream keys instead of signing in** (OAuth parked) | Capture architecture §14 |
| 14 Nov | cjui (not Qt 6); D3D11; WGC and Duplication; no game hooking; MF encoders; own FLV, MP4 and MKV muxers and RTMP; Credential Manager; redacted logs | Capture architecture §0 |

## Browser and Files

| Date | Decision | Source |
|---|---|---|
| 15 Nov | Browser: no extensions, no profiles (workspaces instead), no sync. Priorities: links to other apps, then creative tools | `northray-feature-questions-2026-11.md` |
| 14 Nov | Files: cjui, not WinUI 3; every change through Windows' own file operations; labels kept outside the files | Files architecture §2 and §5 |
| 13 Nov | Browser: **WebView2, not CEF**. The engine is isolated in `src/engine.*` | Browser architecture §1 |

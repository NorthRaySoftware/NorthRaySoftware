# NorthRay Roadmap and Outstanding Work

This document consolidates what's planned, as of suite 0.186.0 (29 November 2026).

**Writing Studio, the director's combined request (26 Nov):** phase 1 (fixes) is 0.94.0; the bible and plan as Markdown is 0.95.0; phase 2a, interface zoom in cjui for every app, is suite 0.172.0. Phase 2b, the writing page's own zoom and Auto width, is 0.97.0; 0.98.0 (suite 0.174.0) makes interface size apply only between the bars. Phase 2c, responsive layouts app by app, began with Writing Studio 0.99.0 (suite 0.175.0: the outline as a drawer, cards under the page, wider Library shelves); suite 0.176.0 finishes it (Capture 0.22.0's panels in rows, the Launcher's narrow banner and app page, Browser 0.9.5's Bookmarks actions; Files already gave way when narrow). Phase 3, tools visible at all times (one-row toolbars you can arrange, Show tools as Menus, Ctrl+K finding tools), is Writing Studio 0.100.0 (suite 0.177.0). Phase 4a, the bible's character icons (colour, symbol as picture or typed character, badge, size setting), is Writing Studio 0.101.0 (suite 0.178.0). Phase 4b (the icons in Writing, on name cards and the corkboard) is 0.102.0 (suite 0.179.0). Phase 4c (the viewpoint icon in print and the ebook, a key, the print checks) is 0.103.0 (suite 0.180.0). The DOCX export, laid out as the typeset book with the viewpoint icons, is 0.104.0 (suite 0.181.0). Phase 5a (the date line as it prints, the book's and a chapter's date format, one source for Writing, PDF, EPUB and DOCX, separate Writing and print switches) is 0.105.0 (suite 0.182.0). Phase 5b (the date line's look and place, scene dates at breaks) is 0.106.0 (suite 0.183.0). Phase 5c (typed date lines into chapter dates) is 0.107.0 (suite 0.184.0), which completes the combined request. The director's outstanding requests of 27 Nov (quotes skip date lines, headings and break marks; Interface size can also scale the bars, menus and messages; scene dates set at their breaks, converted from typed lines, shown in the outline and printed if chosen) are Writing Studio 0.108.0 (suite 0.185.0), with Capture 0.22.1, Browser 0.9.6 and Files 0.9.5.

**Sources:**
- `docs/ROADMAP-2026-11.md` (14 Nov)
- the director's feature answers of 15 Nov (`northray-feature-questions-2026-11.md`) and 18 Nov (`northray-answers-2026-11-18.md`)
- the architecture documents
- the release notes

**How the status was checked.** An item counts as **Built** only when it appears in the release notes or architecture documents. Everything else here is **not confirmed built**. Check the code before assuming either way.

---

## 1. Priorities across the suite (recommended order)

1. **Verify Capture on real hardware.** Recording with a hardware encoder, streaming to a real platform, multistreaming, per-program audio and cameras. These are built but have only been checked against ffmpeg and a local server.
2. **Verify the Writing Studio editor inside the real app on Windows.** WebView2 isn't available in the test environment. This covers the right-click items, pasted pictures, chapter openings, keys reaching the app, the gliding cursor and similar.
3. **Code signing and a signed catalogue**, once the director picks a route (undecided on 26 Nov). Installers currently trigger SmartScreen warnings.
4. **Accessibility: a UI Automation provider in cjui.** It benefits every app.
5. **Housekeeping from the issues list** (`ISSUES_AND_MISSING_INFO.md`): `docs/DESIGN.md`, `docs/studio/FORMAT.md`, the stale `writing-studio.json` metadata.
6. Then feature work, in the director's per-app priorities below.

## 2. NorthRay Launcher

| Item | Status |
|---|---|
| The ten roadmap decisions (auto-updates, tray, cards, tour, install folder, themes, checksums...) | Built (0.19) |
| The 18 Nov polish list (speed and time left, retries, badges, dates, drag order, tray progress and tooltip, About) | Built (0.98) |
| Recent screenshots widget (Today) | Built (0.59) |
| Search across the suite | Not confirmed built |
| Back up every app's settings in one file | Not confirmed built |
| Roll back an app's update | Not confirmed built |
| One feed of every app's release notes | Not confirmed built ("What's new" shows the latest note per app) |
| Code signing, signed manifest, CI | Proposed (architecture document) |

## 3. NorthRay Writing Studio

**Director's priorities:** worldbuilding first, then editing tools; bigger, tested releases.

| Item | Status |
|---|---|
| Roadmap stages 1–3 (focus mode, versions, spelling and hints, timeline, corkboard, structure, boards, wiki links) | Built (0.20–0.23) |
| World bible round 2 (clean-up, templates, galleries, family trees, maps, checks, glossary, magic, spoilers, sharing) | Built (0.31–0.34 and later) |
| 18 Nov polish list (Ctrl+K, cursor, scroll memory, night paper, goal bar, family-tree zoom, and more) | Built (0.35) |
| Maps, calendars, sprints, conlangs, magic pages, bible PDF and wiki, mood and image boards, plot-thread lanes | Built |
| Chapter header pictures, scene-break ornaments, chapter pages, openings in Writing | Built (0.89–0.92) |
| Chapter dates as the book prints them, their look, typed date lines converted | Built (0.105–0.107) |
| Scene dates at their breaks, scenes in the outline, prose-only bible quotes | Built (0.108), not run on Windows |
| Scenes from in-text breaks on Planning's timeline | Proposed (0.108 keeps a scene's date on its break) |
| Viewpoint scene-break marks, a scene's own viewpoint, named scenes | Built (0.109); Writing's display fixed and its Aa option added (0.111). Print and Writing not run on Windows |
| Symbols from NorthRay Glyph in choosers, text, interface and print | Built (0.109), not run on Windows |
| Ambience sounds while writing | Not built (not chosen, 29 Nov) |
| Name generator from the world's sounds (rule-based) | Built (0.125), not run on Windows |
| Goal with a deadline; writing heatmap | Built (0.116), not run on Windows |
| Set-ups and pay-offs; revision checklist per chapter | Built (0.116–0.117); in the plan file (0.121). Not run on Windows |
| Compare two characters; charts (scenes per viewpoint, sentence length, name frequency) | Built (0.117–0.118), not run on Windows |
| Standard manuscript format export; query letter and synopsis templates | Built (0.119); in and out as files (0.122). Not run on Windows |
| USB export and import for a laptop | Not built (not chosen, 29 Nov; GitHub sync covers multi-PC use) |
| Word round trip (comments and tracked changes back) | Built (0.120), not run on Windows |
| iPad sketch import | Not built |
| Series-wide find and replace with preview | Built (0.118), not run on Windows |
| Split view; scratchpad per book | Not built (not chosen, 29 Nov) |
| Import-friendly content: set-ups, goals, checklist, break marks, synopsis, comments, calendars, designs, languages | Built (0.121–0.124), not run on Windows |
| Milestone 10: accessibility, performance and recovery testing | Not done |
| AI features, dictation, dramatis personae | Decided against |
| Read aloud | Reversed 7 Dec 2026 at the director's request; released in 0.160.0 |

## 4. NorthRay Browser

**Director's priorities:** links to other apps first, then creative tools.

| Item | Status |
|---|---|
| History, downloads, blocking, vertical tabs, start page (picture, clock, notes, weather), default-browser offer, reference boards, colour picker | Built |
| 18 Nov polish list (previews, tab windows, mute, zoom per site, session restore...) | Built (0.9) |
| Send to Capture (page or video) | Not confirmed built |
| Screenshots, reader view, side-by-side pages, notes per site | Not confirmed built |
| Tab groups, workspaces, named sessions, pinned app tabs, sleeping tabs | Not confirmed built |
| Save as PDF, always-on-top reference window, font identifier, dictionary on double-click, translate | Not confirmed built |
| Search shortcuts, forced dark, cookie banners declined, password generator, QR code, media button | Not confirmed built |
| Extensions, sync, profiles, private windows | Decided against |

## 5. NorthRay Files

**Director's priorities:** creative file tools, organising, looks and speed. Batch rename was first.

| Item | Status |
|---|---|
| Roadmap decisions (operations, tabs and panes, labels and tags, collections, gallery, preview, search, Windows menu, sidebar, auto-refresh) | Built (0.2–0.6) |
| Batch rename | Built (0.7) |
| 18 Nov polish list | Built (0.8–0.9) |
| Thumbnails for videos, PDFs, PSD and Procreate | Built (0.4.1) |
| Replace File Explorer as the default (optional) | Not built ("later") |
| Duplicates, picture conversion, resizing and rotation, zip, folder compare | Not confirmed built |
| Palette in preview, font previews, video and audio in preview, rename by date taken | Not confirmed built |
| Saved searches, Recent, disk-space map, notes on files, sort Downloads | Not confirmed built |
| Send to Writing Studio boards, drag into Capture's library, folder as a Capture slideshow | Not confirmed built |
| UI Automation; labels that follow outside moves | Planned (architecture §7k) |

## 6. NorthRay Capture

**Director's priorities:** overlay designer and templates first, setup wizard and profiles second. Both are built.

| Item | Status |
|---|---|
| Milestones 1–10 and 0.11–0.21 extras (see its manual) | Built; recording and streaming **unverified on real hardware** |
| Web pages as sources (browser sources), Send to Capture | Built in Capture 0.31.0 (24 Dec 2026); not yet run on Windows. Browser's button not built |
| Vertical canvas per destination | Built in Capture 0.32.0 (25 Dec 2026); a vertical stream or recording not yet run on Windows |
| Replay buffer | Built in Capture 0.30.0 (24 Dec 2026); not yet run with a real encoder |
| Camera background blur or removal; auto-framing | Built in Capture 0.33.0 (25 Dec 2026); not yet tried with a real camera |
| Colour correction | Built in Capture 0.29.0 |
| Import scenes from OBS; back up everything to one file; draw on stream | Not confirmed built |
| Dedicated Stream Deck plug-in | Built in Capture 0.34 (not yet tried with a real Stream Deck) |
| WebM export | Built in Capture 0.35 (designs; not yet tried in a Windows editor) |
| Performance measurement against OBS on the target PC (Milestone 12) | Not done |
| Milestones 11–14 of the original brief | **Unknown** (not in the repository, and the director doesn't have them). Define new milestones from this table |
| Virtual camera, live captions, live bitrate graph, TikTok, Twitch/YouTube sign-in | Decided against or parked |

## 7. NorthRay Glyph (new, 29 Nov 2026)

| Item | Status |
|---|---|
| Symbol designer: pen, shapes, holes, points, undo; sets saved as TrueType fonts; SVG and font export | Built (0.1.0), not run on Windows |
| Glyph symbols in ebooks: fonts inside the EPUB, each symbol named for screen readers | Built (Writing Studio 0.112), not opened in a reader |
| Sync: the shared symbols folder, read by Writing Studio and Capture | Built (0.1.0, Studio 0.109, Capture 0.23), not run on Windows |
| Glyph 0.2 (the director's points 1–9 and 16, 29 Nov): SVG import; tracing a scan, kept faded as a guide; mirror and radial symmetry; join, cut out and overlap; Line tool and Outline a line; templates (scene-break mark, symbol in text, character icon, chapter ornament); real-size previews (in text, as a break, icons, print size, ebook light and dark); print warnings (thin lines, gaps that fill in, tiny dots, outlines that aren't shapes); names, descriptions and tags with search; the description as the ebook's spoken name; PNG and whole-set export | Built (Glyph 0.2.0, suite 0.189.0), not run on Windows |
| Glyph 0.3 (points 10–14): where a symbol is used and books keeping their copy (asked once, published ticked); Edit in Glyph from Writing Studio's chooser and Done back; Insert symbol and `:name:` short codes with a list in Writing; missing sets said once and printed from the book's copy; sets per world plus a shared library | Built (Glyph 0.3.0, Writing Studio 0.113.0, suite 0.190.0), not run on Windows |
| Made-up alphabets (point 15): a whole script mapped to keys, built into a font for a world | Next (the director: "symbols first, fonts later") |
| Full alphabets and metrics; kerning; OpenType features | Planned, with made-up alphabets |
| Colour symbols | Later (the director, 29 Nov: one colour for now) |
| Capture: symbols in any text (a fallback for its custom font collection), a symbol picker | Proposed |
| Browser and Files: symbols in their text | Proposed (cjui's setExtraFonts makes it a few lines each) |

## 8. NorthRay Conlang (new, 29 Nov 2026)

| Item | Status |
|---|---|
| 0.1 (stars first): sound inventory from an IPA chart with examples and audio, syllable rules, romanisation systems, pronunciation guides, word and name generator, inflection tables, sound changes over time, sync with Writing Studio (the same library) | **Released as Conlang 0.1.0 (suite 0.192.0)**, in development; not yet run on Windows. Audio is the writer's own recordings for now |
| 0.1.1: the director's feedback on 0.1 (word lists brought in, checks before breaking, making words again keeps edits, more stress, infixes and other patterns, generator weights and banned runs, guide styles, stressed rules and metathesis, docs) | **Released (suite 0.193.0)**; not yet run on Windows |
| IPA recordings: openly licensed (CC BY-SA allowed for audio), credited, each replaceable by the writer's own | Needs `upload.wikimedia.org` and `commons.wikimedia.org` allowed for the session |
| 0.2: roots and derivation, gaps in the dictionary (searching by word or meaning is already in 0.1), starter lists (Swadesh), grammar notebook, glossed sentences, family trees and borrowing, dialects | Planned |
| 0.3: scripts from NorthRay Glyph, numbers and dates, translation help in Writing (never inventing words), consistency checks, a printed glossary and pronunciation guide | Planned |

## 9. NorthRay Drawing (new, 29 Nov 2026)

| Item | Status |
|---|---|
| 0.1: layers, blend modes, masks, selections; pressure brushes (touch now; pen untested); vector and raster in one file; unlimited undo and timelapse; map mode (coast, river, mountain and forest brushes, scale bars, compass roses, curved labels, pins shared with the bible's maps) | **Released as Drawing 0.1.0 (suite 0.194.0)**; not yet run on Windows; pen pressure untested |
| 0.2: character sheets (turnarounds, palettes synced to the bible page), reference boards | Planned |
| 0.3: cover art on Writing Studio's own wrap (spine, bleed, safe areas), chapter header and interior art into Typesetting, soft proofing, DPI warnings | Planned |
| Hand-made by design: no generative AI, said plainly | A rule from the start (the suite's own) |
| One picture library: Writing Studio's Artwork, opened by Drawing and Glyph; Edit in Drawing from any picture | Planned |

## 10. Abandoned

**SkillSwap: abandoned** (26 Nov 2026). Not coming back. The broken build option was removed; dormant rules and metadata remain until deleted.

// Chapter header pictures (0.89): choosing the picture or ornament a chapter or part opens with, the book's defaults
// for chapters and parts (Typesetting's design card), a chapter's or part's own (Planning's details), and a viewpoint
// character's (⋯ on their page). Kept by studio::headers; the typesetter, ebook, review copy and Plans page draw them.
#include "studio_app.hpp"
#include "studio/chapter_dates.hpp"
#include "studio/icons.hpp"
#include "studio/typeset.hpp"
#include "cjui/dialog.hpp"
#include "cjui/menu.hpp"

#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <cmath>
#include <fstream>

namespace nrs {

using namespace studio;

static std::wstring w(const std::string& s) { return widen(s); }

static int popupAtCursor(HWND owner, const std::vector<std::wstring>& items, int checked = -1) {
    HMENU m = CreatePopupMenu();
    for (size_t i = 0; i < items.size(); ++i)
        AppendMenuW(m, MF_STRING | ((int)i == checked ? MF_CHECKED : 0), 1 + (UINT)i, items[i].c_str());
    POINT pt;
    GetCursorPos(&pt);
    const int cmd = (int)cjui::trackMenu(m, pt, owner);
    DestroyMenu(m);
    return cmd - 1;
}

// A picture from the Artwork library (newest first; the menu searches when long) or from a file, which is added to it.
std::string StudioApp::pickPicture(const std::wstring& title) {
    std::vector<const Artwork*> arts;
    for (const Artwork& a : lib_->artworks())
        if (!a.deleted && !a.blob.empty()) arts.push_back(&a);
    std::sort(arts.begin(), arts.end(), [](const Artwork* a, const Artwork* b) { return a->created > b->created; });
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, 1, L"From a file…");
    if (!arts.empty()) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    for (size_t i = 0; i < arts.size() && i < 400; ++i) {
        std::wstring name = w(arts[i]->name.empty() ? std::string("Picture") : arts[i]->name);
        if (arts[i]->width > 0) name += L"  (" + std::to_wstring(arts[i]->width) + L" × " + std::to_wstring(arts[i]->height) + L")";
        AppendMenuW(m, MF_STRING, 2 + (UINT)i, name.c_str());
    }
    POINT pt;
    GetCursorPos(&pt);
    const int cmd = (int)cjui::trackMenu(m, pt, hwnd());
    DestroyMenu(m);
    if (cmd >= 2) return arts[(size_t)cmd - 2]->blob;
    if (cmd != 1) return {};
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return {};
    COMDLG_FILTERSPEC spec[] = {{L"Pictures (PNG, JPEG, GIF, WebP, BMP)", L"*.png;*.jpg;*.jpeg;*.gif;*.webp;*.bmp"}};
    dlg->SetFileTypes(1, spec);
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_FORCEFILESYSTEM);
    dlg->SetTitle(title.c_str());
    std::wstring path;
    if (SUCCEEDED(dlg->Show(hwnd()))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR p = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { path = p; CoTaskMemFree(p); }
            item->Release();
        }
    }
    dlg->Release();
    if (path.empty()) return {};
    std::ifstream f(path.c_str(), std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (bytes.empty() || bytes.size() > 80 * 1024 * 1024) { flash(L"That picture couldn't be read.", 5); return {}; }
    std::wstring name = path.substr(path.find_last_of(L"\\/") + 1);
    if (const size_t dot = name.rfind(L'.'); dot != std::wstring::npos) name.resize(dot);
    const Id aid = lib_->addArtwork(bytes, narrow(name), "Chapter headers");
    const Artwork* a = aid.empty() ? nullptr : lib_->artwork(aid);
    if (!a) { flash(L"That file isn't a picture Writing Studio can read (PNG, JPEG, GIF, WebP or BMP).", 6); return {}; }
    return a->blob;
}

// The chooser: a preview of how the opening will look, then the picture or symbol, its size, where the title sits and
// (over it) how it reads. `own` is what's chosen here; `fallback`, when given, is what applies without it (a chapter's
// viewpoint's or the book's), shown faintly with what it is.
void StudioApp::headerChooser(const std::string& id, const Rect& c, float& y, const headers::Header& own, bool forNode,
                              const std::optional<headers::Resolved>& fallback, const std::wstring& title,
                              std::function<void(const headers::Header&)> save) {
    const bool chosen = own.none || !own.empty();
    const headers::Header shown = chosen ? own : fallback ? fallback->header : headers::Header{};
    const bool showing = !shown.none && !shown.empty();
    // The preview: a little page top.
    const Rect pv{c.x, y, c.w, 96};
    gfx_.fillRounded(pv, 8, pal_.dark ? pal_.sunken : hexColor("#FBF8F1"));
    gfx_.strokeRounded(pv, 8, pal_.rule);
    {
        const Rect in = pv.inset(12);
        const std::wstring t = title.empty() ? std::wstring(L"Chapter title") : title;
        auto titleAt = [&](float ty, cjui::Color ink) {
            gfx_.text(t, {in.x, ty, in.w, 20}, Font::BodyStrong, ink, {Align::Center, false, true, true});
        };
        if (!showing) {
            titleAt(in.y + in.h / 2 - 10, pal_.ink);
            if (shown.none) gfx_.text(L"No header", {in.x, in.bottom() - 14, in.w, 14}, Font::Small, pal_.inkFaint, {Align::Center, false});
        } else if (shown.blob.empty()) {
            const float s = 30;
            const float oy = shown.title == "above" ? in.bottom() - s : in.y;
            drawSymbol(shown.symbol, {in.x + (in.w - s) / 2, oy, s, s}, pal_.ink, cjui::Icon::Star);
            titleAt(shown.title == "above" ? in.y : in.bottom() - 20, pal_.ink);
        } else {
            const std::wstring path = w(lib_->blobPath(shown.blob));
            float ph = shown.size == "ornament" ? 34.0f : shown.title == "over" ? in.h : shown.size == "band" ? std::min(in.h - 26, in.w / 3.2f) : in.h - 26;
            float pw = shown.size == "ornament" ? 34.0f * 1.4f : shown.size == "band" || shown.title == "over" ? in.w : std::min(in.w, ph * 1.6f);
            const float px = in.x + (in.w - pw) / 2;
            const float py = shown.title == "over" ? in.y : shown.title == "above" ? in.bottom() - ph : in.y;
            const Rect pr{px, py, pw, ph};
            if (!gfx_.drawImageRounded(path, pr, 4)) gfx_.fillRounded(pr, 4, pal_.rule);
            if (shown.title == "over") {
                const bool dark = shown.tone == "dark";
                gfx_.fillRounded(pr, 4, dark ? cjui::Color{0, 0, 0, 0.58f} : pal_.paper.withAlpha(0.7f));
                titleAt(pr.y + pr.h / 2 - 10, dark ? cjui::Color{1, 1, 1, 1} : pal_.ink);
            } else titleAt(shown.title == "above" ? in.y : in.bottom() - 20, pal_.ink);
        }
    }
    y += pv.h + 6;
    // Where it comes from, when it isn't chosen here.
    if (!chosen) {
        std::wstring from;
        if (fallback) {
            if (fallback->from == "viewpoint") {
                const Entry* v = lib_->entry(fallback->viewpoint);
                from = (v ? w(v->name) : std::wstring(L"The viewpoint")) + (fallback->header.blob.empty() ? L"'s symbol, from the viewpoint" : L"'s header picture, from the viewpoint");
            } else if (fallback->from == "chapters") from = L"The book's header for chapters (Typesetting)";
            else if (fallback->from == "parts") from = L"The book's header for parts (Typesetting)";
        } else from = forNode ? L"No header: none chosen here or for the book" : L"None yet";
        y += gfx_.text(from, {c.x, y, c.w, 40}, Font::Small, pal_.inkFaint, {Align::Left, true}) + 8;
    }
    // Picture, symbol, and taking them off.
    {
        float bx = c.x;
        auto small = [&](const std::string& bid, const std::wstring& label, std::function<void()> act) {
            const float bw = buttonWidth(label, Font::Small) + 4;
            if (bx + bw > c.right() + 1 && bx > c.x) { bx = c.x; y += 36; }
            button(bid, {bx, y, bw, 30}, label, std::move(act));
            bx += bw + 8;
        };
        small(id + ":pic", own.blob.empty() ? L"Choose a picture…" : L"Change the picture…", [this, own, save, title] {
            const std::string blob = pickPicture(L"A header picture");
            if (blob.empty()) return;
            headers::Header h = own;
            h.none = false;
            h.blob = blob;
            h.symbol.clear();
            if (h.size == "ornament" && own.blob.empty() && !own.symbol.empty()) h.size = "band";
            save(h);
        });
        small(id + ":sym", L"Symbol…", [this, own, save] {
            chooseSymbol(own.symbol, L"No symbol", [own, save](const std::string& s) {
                headers::Header h = own;
                h.none = false;
                h.symbol = s;
                if (!s.empty()) { h.blob.clear(); h.size = "ornament"; if (h.title == "over") h.title = "below"; }
                save(h);
            }, false);
        });
        if (!own.blob.empty())
            small(id + ":alt", own.alt.empty() ? L"Describe it…" : L"Change the description…", [this, own, save] {
                std::wstring v = w(own.alt);
                if (!cjui::askText(hwnd(), L"Describe the header picture",
                                   L"For readers of the ebook who can't see it. Leave it empty if it's only decoration: readers then skip it.", v, L"Keep"))
                    return;
                headers::Header h = own;
                h.alt = narrow(v);
                while (!h.alt.empty() && h.alt.back() == ' ') h.alt.pop_back();
                save(h);
            });
        if (chosen) small(id + ":clear", forNode ? L"Use the default" : L"Remove", [save] { save(headers::Header{}); });
        if (forNode && !own.none) small(id + ":none", L"No header here", [save] { headers::Header h; h.none = true; save(h); });
        y += 42;
    }
    if (!chosen || own.none) return;
    if (!own.blob.empty()) {
        y += gfx_.text(own.alt.empty() ? L"Not described: the ebook treats it as decoration, and readers skip it."
                                       : L"Described as \u201C" + w(own.alt) + L"\u201D",
                       {c.x, y - 4, c.w, 40}, Font::Small, pal_.inkFaint) + 8;
    }
    // How it sits.
    auto label = [&](const std::wstring& t) {
        gfx_.text(t, {c.x, y, c.w, 18}, Font::Small, pal_.inkMuted, {Align::Left, false});
        y += 22;
    };
    if (!own.blob.empty()) {
        label(L"Size");
        segmented(id + ":size", {c.x, y, c.w, 28}, {L"Full width", L"Band", L"Ornament"},
                  own.size == "full" ? 0 : own.size == "ornament" ? 2 : 1, [own, save](int i) {
                      headers::Header h = own;
                      h.size = i == 0 ? "full" : i == 2 ? "ornament" : "band";
                      save(h);
                  });
        y += 38;
    }
    label(L"The title");
    if (own.blob.empty()) {
        segmented(id + ":title", {c.x, y, c.w, 28}, {L"Under it", L"Above it"}, own.title == "above" ? 1 : 0, [own, save](int i) {
            headers::Header h = own;
            h.title = i == 1 ? "above" : "below";
            save(h);
        });
        y += 38;
        return;
    }
    segmented(id + ":title", {c.x, y, c.w, 28}, {L"Under it", L"Above it", L"Over it"},
              own.title == "above" ? 1 : own.title == "over" ? 2 : 0, [own, save](int i) {
                  headers::Header h = own;
                  h.title = i == 1 ? "above" : i == 2 ? "over" : "below";
                  save(h);
              });
    y += 38;
    if (own.title == "over") {
        label(L"Over the picture");
        segmented(id + ":tone", {c.x, y, c.w, 28}, {L"Light title, darkened", L"Ink title, faded"}, own.tone == "fade" ? 1 : 0, [own, save](int i) {
            headers::Header h = own;
            h.tone = i == 1 ? "fade" : "dark";
            save(h);
        });
        y += 38;
    }
}

// A viewpoint character's own header picture: ⋯ on their page.
void StudioApp::chooseViewpointHeader(const Id& entry) {
    const Entry* e = lib_->entry(entry);
    if (!e) return;
    const std::string blob = pickPicture(L"A chapter header picture for " + w(e->name));
    if (blob.empty()) return;
    const Entry before = *lib_->entry(entry);
    Entry u = before;
    u.headerBlob = blob;
    lib_->updateEntry(u);
    flashUndo(L"Chapters seen through " + w(u.name) + L"'s eyes now open with this picture, unless they choose their own.",
              [this, before] { lib_->updateEntry(before); invalidate(); }, 8);
    invalidate();
}

// ------------------------------------------------- the opening over the text in Writing (0.92)

nlohmann::json StudioApp::chapterHeadJson(const ManuscriptNode& n) {
    nlohmann::json j = nlohmann::json::object();
    const headers::BookHeaders hb = headers::read(*lib_, n.bookId);
    if (const auto h = headers::resolve(*lib_, n, hb)) {
        nlohmann::json hj = {{"size", h->header.size}, {"title", h->header.title}, {"tone", h->header.tone}};
        if (!h->header.blob.empty()) { hj["blob"] = h->header.blob; hj["alt"] = h->header.alt; }
        else if (headers::printableSymbol(h->header.symbol)) hj["symbol"] = h->header.symbol;
        if (hj.contains("blob") || hj.contains("symbol")) j["header"] = hj;
    }
    if (n.kind == NodeKind::Part) return j;
    // Its date line (phase 5, 0.105): written in the book's date format or the chapter's own, the same text the book,
    // ebook and Word document print; a scene's only when it differs from its chapter's.
    const auto line = studio::dates::lineFor(*lib_, n);
    // The line in parts with their looks, its alignment and place (5b, 0.106), for the editor to show as it prints.
    auto put = [&](const studio::dates::Lines& ln) {
        j["date"] = ln.date;
        if (!ln.time.empty()) j["time"] = ln.time;
        auto segs = [&](const std::vector<studio::dates::Seg>& v) {
            nlohmann::json a = nlohmann::json::array();
            for (const auto& sg : v) {
                const studio::dates::PartLook& pl = sg.part == 1 ? ln.look.era : sg.part == 2 ? ln.look.time : ln.look.date;
                a.push_back({{"t", sg.text}, {"b", pl.bold}, {"i", pl.italic}, {"c", pl.caps}});
            }
            return a;
        };
        j["dateParts"] = segs(ln.dateSegs);
        j["timeParts"] = segs(ln.timeSegs);
        j["dateAlign"] = ln.look.align;
        j["datePlace"] = ln.look.position;
    };
    if (n.kind == NodeKind::Scene) {
        const ManuscriptNode* parent = lib_->node(n.parentId);
        const auto chapterLine = parent ? studio::dates::lineFor(*lib_, *parent) : std::nullopt;
        if (line && (!chapterLine || chapterLine->date != line->date || chapterLine->time != line->time)) put(*line);
    } else {
        if (line) put(*line);
        else j["dated"] = false;
    }
    // Its scenes' own dates (0.108), by "day|time|part", for the lines under their breaks.
    {
        nlohmann::json sl = nlohmann::json::object();
        for (const auto& sc : studio::dates::scenesOf(*lib_, n)) {
            if (sc.number == 1 || !sc.dated) continue;
            nlohmann::json a = {{"day", sc.day}};
            if (sc.time.minutes >= 0) a["time"] = sc.time.minutes;
            else if (!sc.time.part.empty()) a["part"] = sc.time.part;
            sl[sceneKey(sc.day, sc.time.minutes, sc.time.part)] = sceneLineJson(n, a.dump());
        }
        if (!sl.empty()) j["sceneLines"] = sl;
    }
    j["breakMarks"] = breakMarksJson(n);   // viewpoint marks at the breaks (0.109)
    // Whose eyes it's seen through: their portrait, else their symbol, else initials, ringed in their colour.
    Id pov = n.povId;
    if (pov.empty() && n.kind == NodeKind::Chapter)
        for (const ManuscriptNode* s : lib_->manuscriptOf(n.bookId))
            if (s->parentId == n.id && !s->povId.empty()) { pov = s->povId; break; }
    if (const Entry* e = pov.empty() ? nullptr : lib_->entry(pov); e && !e->deleted) {
        // The same icon as the bible's (4b, 0.102): its picture with its symbol as a badge, or its symbol or initials
        // on its colour.
        nlohmann::json pj = iconJson(*e);
        pj["id"] = e->id;
        pj["name"] = e->name;
        j["pov"] = pj;
    }
    return j;
}

void StudioApp::sendHead(bool always) {
    if (!editor_.ready() || currentNode_.empty()) return;
    const ManuscriptNode* n = lib_->node(currentNode_);
    if (!n) return;
    const std::string now = chapterHeadJson(*n).dump();
    if (!always && now == lastHead_) return;
    lastHead_ = now;
    editor_.send(nlohmann::json{{"type", "head"}, {"head", nlohmann::json::parse(now)}}.dump());
}

// The chapter's header picture, from Writing's Chapter tools and the text's right-click menu.
std::vector<StudioApp::ToolItem> StudioApp::headerTools(const Id& node) {
    std::vector<ToolItem> t;
    const ManuscriptNode* n = lib_->node(node);
    if (!n) return t;
    const headers::BookHeaders hb = headers::read(*lib_, n->bookId);
    const auto own = hb.nodes.find(node);
    const bool chosen = own != hb.nodes.end();
    auto save = [this, node, book = n->bookId](std::function<void(headers::Header&)> change) {
        headers::BookHeaders b = headers::read(*lib_, book);
        headers::Header h = b.nodes.count(node) ? b.nodes[node] : headers::Header{};
        h.none = false;
        change(h);
        if (h.none || !h.empty()) b.nodes[node] = h;
        else b.nodes.erase(node);
        headers::write(*lib_, book, b);
        sendHead(true);
        invalidate();
    };
    t.push_back(ToolItem::item(chosen && !own->second.blob.empty() ? L"Change the picture…" : L"Choose header picture…", [this, save] {
        const std::string blob = pickPicture(L"A header picture");
        if (blob.empty()) return;
        save([blob](headers::Header& h) { h.blob = blob; h.symbol.clear(); if (h.size == "ornament") h.size = "band"; });
    }));
    t.push_back(ToolItem::item(L"An ornament or symbol…", [this, save, cur = chosen ? own->second.symbol : std::string()] {
        chooseSymbol(cur, L"No symbol", [save](const std::string& s) {
            save([s](headers::Header& h) { h.symbol = s; if (!s.empty()) { h.blob.clear(); h.size = "ornament"; if (h.title == "over") h.title = "below"; } });
        }, false);
    }));
    if (chosen) t.push_back(ToolItem::item(L"Remove (use the default)", [this, node, book = n->bookId] {
        headers::BookHeaders b = headers::read(*lib_, book);
        b.nodes.erase(node);
        headers::write(*lib_, book, b);
        sendHead(true);
    }));
    if (!(chosen && own->second.none))
        t.push_back(ToolItem::item(L"No header for this one", [save](void) { save([](headers::Header& h) { h = headers::Header{}; h.none = true; }); }));
    t.push_back(ToolItem::line());
    t.push_back(ToolItem::item(L"Size, title and the rest…", [this, bid = n->bookId, node] {
        openPlanning(bid);
        pl_.view = 0;
        openPlanPage(node);
    }));
    return t;
}

// The date over the text clicked: the chapter's details, with its date ready to change.
void StudioApp::editWhenInWriting() {
    if (currentNode_.empty()) return;
    setFocus({Focus::Node, currentNode_, {}});
    settings_.writingDetails = true;
    saveSettings();
    focusFieldSoon_ = FStoryDay;
    invalidate();
}

// ------------------------------------------------- a scene's own date at its break (0.108)

std::string StudioApp::sceneKey(double day, int minutes, const std::string& part) {
    // As the editor writes it: String(day) | String(time) | part.
    char d[40];
    std::snprintf(d, sizeof d, "%.15g", day);
    return std::string(d) + "|" + (minutes >= 0 ? std::to_string(minutes) : std::string()) + "|" + (minutes >= 0 ? std::string() : part);
}

nlohmann::json StudioApp::sceneLineJson(const ManuscriptNode& n, const std::string& attrsJson) {
    nlohmann::json j = nlohmann::json::object();
    if (const auto ln = studio::dates::breakLine(*lib_, n, attrsJson)) {
        j["date"] = ln->date;
        auto segs = [&](const std::vector<studio::dates::Seg>& v) {
            nlohmann::json a = nlohmann::json::array();
            for (const auto& sg : v) {
                const studio::dates::PartLook& pl = sg.part == 1 ? ln->look.era : sg.part == 2 ? ln->look.time : ln->look.date;
                a.push_back({{"t", sg.text}, {"b", pl.bold}, {"i", pl.italic}, {"c", pl.caps}});
            }
            return a;
        };
        j["dateParts"] = segs(ln->dateSegs);
        j["timeParts"] = segs(ln->timeSegs);
        j["align"] = ln->look.align;
        return j;
    }
    // A timeline in story days: "Day 12", as the timeline writes it.
    const nlohmann::json a = nlohmann::json::parse(attrsJson, nullptr, false);
    if (a.is_object() && a.contains("day") && a["day"].is_number()) j["date"] = narrow(storyDayText(n.bookId, a["day"].get<double>()));
    return j;
}

StudioApp::BreakAt StudioApp::breakFrom(const nlohmann::json& m) {
    BreakAt b;
    b.sid = m.value("sid", "");
    b.scene = m.value("scene", 0);
    if (m.contains("pov") && m["pov"].is_string()) b.pov = m["pov"].get<std::string>();
    if (m.contains("name") && m["name"].is_string()) b.name = m["name"].get<std::string>();
    if (m.contains("day") && m["day"].is_number()) {
        b.dated = true;
        b.day = m["day"].get<double>();
        if (m.contains("time") && m["time"].is_number_integer()) b.minutes = m["time"].get<int>();
        else if (m.contains("part") && m["part"].is_string()) b.part = m["part"].get<std::string>();
    }
    return b;
}

// "Set this scene's date…" or its date under the break clicked: the details card shows the scene ("Scene 2 of The
// Harbour") with the same Date and Time of day fields as a chapter's, ready to type in.
void StudioApp::openBreakWhen(const BreakAt& b) {
    if (currentNode_.empty() || b.sid.empty()) return;
    commitFields();
    breakAt_ = b;
    loadedFocus_ = {Focus::None, "-", ""};   // loaded again, even for the same break
    setFocus({Focus::Node, currentNode_, "break:" + b.sid});
    settings_.writingDetails = true;
    saveSettings();
    focusFieldSoon_ = FStoryDay;
    invalidate();
}

int StudioApp::sceneNumberOf(const ManuscriptNode& n) const {
    if (n.kind != NodeKind::Scene) return 0;
    int k = 0;
    for (const ManuscriptNode* s : lib_->childrenOf(n.bookId, n.parentId)) {
        if (s->kind != NodeKind::Scene) continue;
        ++k;
        if (s->id == n.id) return k;
    }
    return 0;
}

void StudioApp::drawBreakPanel(const Rect& c, float& y, const ManuscriptNode& n) {
    std::wstring kicker = L"Scene " + std::to_wstring(std::max(2, breakAt_.scene)) + L" of " + nodeLabel(n);
    CharUpperBuffW(kicker.data(), (DWORD)kicker.size());
    panelHeading(c, y, kicker, true);
    y = panelField(c, y, L"Name (for you; never printed)", FName);   // 0.109
    y += gfx_.text(L"Its own date, when it happens on another day (or at another time) than the chapter's. "
                   L"Writing shows it under the scene break.", {c.x, y, c.w, 60}, Font::Small, pal_.inkMuted) + 10;
    panelHeading(c, y, L"WHEN IN THE STORY", false);
    const bool inCal = timelineInCalendar(n.bookId);
    y = panelField(c, y, inCal ? L"Date (blank: the chapter's)" : L"Story day (blank: the chapter's)", FStoryDay);
    if (inCal) y = panelField(c, y, L"Time of day (14:30, dawn, evening)", FTimeOfDay);
    if (const auto ch = studio::dates::lineFor(*lib_, n))
        y += gfx_.text(L"The chapter's: " + w(ch->date) + (ch->time.empty() ? L"" : L", " + w(ch->time)), {c.x, y, c.w, 40}, Font::Small,
                       pal_.inkFaint) + 6;
    {
        const bool on = studio::dates::printsSceneDates(*lib_, n.bookId);
        y += gfx_.text(on ? L"Printed under its scene break when it differs from the chapter's."
                          : L"Not printed: Typesetting › Chapter dates turns on “A scene's own date at its scene break”.",
                       {c.x, y, c.w, 60}, Font::Small, pal_.inkFaint) + 8;
    }
    float bx = c.x, bw = 0;
    if (breakAt_.dated) {
        smallButton("break:clear", bx, y, L"No date of its own", [this] {
            setFieldText(FStoryDay, "");
            setFieldText(FTimeOfDay, "");
            dirty_ = true;
            commitFields();
            loadedFocus_ = {Focus::None, "-", ""};
        }, &bw);
        bx += bw + 8;
    }
    smallButton("break:chapter", bx, y, L"The chapter's details", [this] { setFocus({Focus::Node, currentNode_, {}}); }, &bw);
    y += 40;
}

void StudioApp::loadBreakFields() {
    const ManuscriptNode* n = lib_->node(focus_.id);
    if (n) setFieldText(FName, breakAt_.name);   // 0.109
    if (!n || !breakAt_.dated) return;
    if (timelineInCalendar(n->bookId)) {
        setFieldText(FStoryDay, narrow(storyDayText(n->bookId, breakAt_.day)));
        if (breakAt_.minutes >= 0 || !breakAt_.part.empty()) {
            const studio::cal::Calendar cc = studio::cal::calendarOfBook(*lib_, n->bookId);
            setFieldText(FTimeOfDay, studio::cal::timeOfDayText(cc.empty() ? studio::cal::gregorian() : cc, {breakAt_.minutes, breakAt_.part}));
        }
    } else {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%g", breakAt_.day);
        setFieldText(FStoryDay, buf);
    }
}

void StudioApp::commitBreakFields() {
    const ManuscriptNode* n = lib_->node(loadedFocus_.id);
    if (!n || loadedFocus_.contextSeries != "break:" + breakAt_.sid) return;
    BreakAt b = breakAt_;
    // Its name (0.109).
    if (const std::string nm = fieldText(FName); nm != breakAt_.name) {
        breakAt_.name = b.name = nm;
        if (editor_.ready() && n->id == currentNode_)
            editor_.send(nlohmann::json{{"type", "breakName"}, {"sid", b.sid}, {"name", nm}}.dump());
        sceneCache_.clear();
    }
    const std::string d = fieldText(FStoryDay), tm = fieldText(FTimeOfDay);
    if (d.empty()) { b.dated = false; b.minutes = -1; b.part.clear(); }
    else {
        char* end = nullptr;
        const double v = std::strtod(d.c_str(), &end);
        const bool number = end && *end == 0 && std::isfinite(v);
        if (timelineInCalendar(n->bookId)) {
            const studio::cal::Calendar c = studio::cal::calendarOfBook(*lib_, n->bookId);
            if (const auto dt = studio::cal::parseDate(c, d)) {
                b.dated = true;
                b.day = (double)(studio::cal::toDay(c, *dt) - studio::cal::storySpan(*lib_, n->bookId).start);
            } else if (number) { b.dated = true; b.day = v; }
            else if (!breakAt_.dated || d != narrow(storyDayText(n->bookId, breakAt_.day)))
                flash(L"That isn't a date in the world's calendar (try 3 Frostmoon 1204).", 5);
            if (tm.empty()) { b.minutes = -1; b.part.clear(); }
            else if (const auto tt = studio::cal::parseTimeOfDay(c, tm)) { b.minutes = tt->minutes; b.part = tt->part; }
            else if (tm != studio::cal::timeOfDayText(c, {breakAt_.minutes, breakAt_.part}))
                flash(L"That isn't a time of day: try 14:30, 2:30 pm, or one of the calendar's times (dawn, evening…).", 5);
        } else if (number) { b.dated = true; b.day = v; }
    }
    if (b.dated == breakAt_.dated && b.day == breakAt_.day && b.minutes == breakAt_.minutes && b.part == breakAt_.part) return;
    breakAt_ = b;
    nlohmann::json attrs = nlohmann::json::object();
    if (b.dated) {
        attrs["day"] = b.day;
        if (b.minutes >= 0) attrs["time"] = b.minutes;
        else if (!b.part.empty()) attrs["part"] = b.part;
    }
    nlohmann::json msg = {{"type", "breakDate"}, {"sid", b.sid}, {"attrs", attrs}};
    if (b.dated) {
        msg["key"] = sceneKey(b.day, b.minutes, b.part);
        msg["line"] = sceneLineJson(*n, attrs.dump());
    }
    if (editor_.ready() && n->id == currentNode_) editor_.send(msg.dump());
    // A date unlike its chapter's, in a book that doesn't print scene dates yet: ask once (0.108).
    if (b.dated) {
        const auto own = studio::dates::breakLine(*lib_, *n, attrs.dump());
        const auto ch = studio::dates::lineFor(*lib_, *n);
        if (own && (!ch || ch->date != own->date || ch->time != own->time)) askSceneDatesSoon(n->bookId);
    }
    sceneCache_.clear();
}

void StudioApp::askSceneDatesSoon(const Id& book) {
    if (studio::dates::printsSceneDates(*lib_, book) || studio::dates::askedSceneDates(*lib_, book)) return;
    pendingSceneAsk_ = book;
    SetTimer(hwnd(), kSceneAskTimer, 300, nullptr);
}

void StudioApp::askSceneDates() {
    const Id book = pendingSceneAsk_;
    pendingSceneAsk_.clear();
    if (book.empty() || !lib_ || studio::dates::printsSceneDates(*lib_, book) || studio::dates::askedSceneDates(*lib_, book)) return;
    studio::dates::setAskedSceneDates(*lib_, book);
    const int r = cjui::messageBox(hwnd(),
        L"This scene's date is different from its chapter's. The book, ebook and Word document can print a scene's own date "
        L"under its scene break, in the chapter's date format.\n\nYou can change this later in Typesetting › Chapter dates "
        L"(“A scene's own date at its scene break”).",
        L"Print scene dates at their breaks?", MB_YESNO | MB_ICONQUESTION);
    if (r == IDYES) {
        studio::dates::setPrintsSceneDates(*lib_, book, true);
        flash(L"Scene dates print at their breaks. Typesetting › Chapter dates can turn it off.", 5);
    }
    invalidate();
}

// ------------------------------------------------- viewpoint scene breaks (0.109)

// For the editor (0.111): whether the book's design prints viewpoint marks, the book's own mark (what a break keeps when its
// viewpoint has none that prints), the chapter's viewpoint and each possible viewpoint's mark ({t} or {blob}) with their
// name for the break's tooltip, and `drawn` when their symbol is one of the app's drawn icons (screen-only).
nlohmann::json StudioApp::breakMarksJson(const ManuscriptNode& n) {
    const studio::typeset::EditorMarks em = studio::typeset::editorBreakMarks(*lib_, n);
    nlohmann::json book = nlohmann::json::object();
    if (em.book.blob.size() == 64) book["blob"] = em.book.blob;
    else book["t"] = em.book.text.empty() ? std::string("* * *") : em.book.text;
    nlohmann::json j = {{"on", em.print}, {"book", book}, {"chapter", em.chapter}, {"marks", nlohmann::json::object()}};
    for (const auto& [id, who] : em.people) {
        nlohmann::json m = {{"name", who.name}};
        if (who.mark) {
            if (!who.mark->blob.empty()) m["blob"] = who.mark->blob;
            else m["t"] = who.mark->text;
        }
        if (who.drawn) m["drawn"] = true;
        j["marks"][id] = m;
    }
    return j;
}

// "Set this scene's viewpoint…": the chapter's, or one of the world's characters, kept on the break.
void StudioApp::chooseBreakViewpoint(const BreakAt& b) {
    const ManuscriptNode* n = lib_->node(currentNode_);
    const studio::Book* bk = n ? lib_->book(n->bookId) : nullptr;
    if (!n || !bk || b.sid.empty()) return;
    std::vector<const Entry*> people;
    for (const Entry* e : bk->worldId.empty() ? lib_->entriesOf({}, bk->id) : lib_->entriesOf(bk->worldId))
        if (e->kind == "character" || e->kind == "creature") people.push_back(e);
    if (people.empty()) { flash(L"Add characters in Worldbuilding first; then choose whose eyes this scene is seen through.", 6); return; }
    const Entry* chapterPov = lib_->entry(studio::icons::viewpointOf(*lib_, *n));
    std::vector<std::wstring> items{chapterPov ? L"The chapter's (" + w(chapterPov->name) + L")" : std::wstring(L"The chapter's (none)")};
    int cur = 0;
    for (size_t i = 0; i < people.size(); ++i) {
        items.push_back(w(people[i]->name));
        if (people[i]->id == b.pov) cur = (int)i + 1;
    }
    const int i = popupAtCursor(hwnd(), items, cur);
    if (i < 0 || i == cur) return;
    const std::string pov = i == 0 ? std::string() : people[(size_t)i - 1]->id;
    if (editor_.ready()) editor_.send(nlohmann::json{{"type", "breakPov"}, {"sid", b.sid}, {"pov", pov}}.dump());
    const studio::typeset::Design d = studio::typeset::designFromJson(lib_->setting("typeset:" + n->bookId));
    flash(i == 0 ? L"This scene is seen through the chapter's viewpoint."
                 : L"This scene is seen through " + items[(size_t)i] + L"'s eyes." +
                       (d.povBreaks ? L"" : L" Typesetting › Scene breaks can give its break their mark."), 6);
}

// ------------------------------------------------- scene names (0.109)

void StudioApp::nameSceneUi(const Id& chapter, int number, const std::string& sid, const std::optional<std::string>& current) {
    const ManuscriptNode* n = lib_->node(chapter);
    if (!n || number < 1) return;
    if (editor_.ready() && chapter == currentNode_) editor_.send(R"({"type":"flush"})");
    std::string now = current ? *current : std::string();
    std::string breakId = sid;
    if (!current || (number > 1 && breakId.empty()))
        for (const auto& sc : studio::dates::scenesOf(*lib_, *n))
            if (sc.number == number) { if (!current) now = sc.name; if (breakId.empty()) breakId = sc.sid; }
    std::wstring v = w(now);
    if (!cjui::askText(hwnd(), L"Scene " + std::to_wstring(number) + L" of " + nodeLabel(*n),
                       L"A name for this scene, for you: shown in the outline, Planning and under its break; never printed.", v, L"Name it"))
        return;
    const std::string name = narrow(v);
    if (name == now) return;
    if (number > 1 && chapter == currentNode_ && editor_.ready()) {
        // The open chapter: the editor holds its text, so the name goes there (and saves with it); a break without an id
        // is found by its scene's number.
        editor_.send(nlohmann::json{{"type", "breakName"}, {"sid", breakId}, {"scene", number}, {"name", name}}.dump());
    } else if (!studio::dates::setSceneName(*lib_, *n, number, name)) {
        flash(L"The scene couldn't be named: " + w(lib_->lastError()), 6);
        return;
    }
    sceneCache_.clear();
    flash(name.empty() ? L"Scene " + std::to_wstring(number) + L" has no name now." : L"Scene " + std::to_wstring(number) + L" is “" + v + L"”.");
    invalidate();
}

// ------------------------------------------------- NorthRay Glyph's symbols (0.109)

void StudioApp::refreshSymbols() {
    if (symbolsFolder_.empty()) {
        PWSTR local = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local)) && local) symbolsFolder_ = glyph::sharedFolder(narrow(local));
        if (local) CoTaskMemFree(local);
        if (symbolsFolder_.empty()) return;
    }
    const std::string st = glyph::stamp(symbolsFolder_);
    if (st == symbolsStamp_) return;
    symbolsStamp_ = st;
    symbols_ = glyph::catalogue(symbolsFolder_);
    const std::vector<std::string> files = glyph::fontFiles(symbolsFolder_);
    studio::typeset::setSharedSymbols(files, st);
    // Each symbol's font and description, for the ebook (its spoken names, 0.111).
    {
        std::map<std::uint32_t, studio::typeset::SharedSymbol> chars;
        for (const auto& p : symbols_)
            for (const auto& g : p.glyphs)
                if (g.code) chars.emplace(g.code, studio::typeset::SharedSymbol{symbolsFolder_ + "\\" + p.font, g.name, g.description});   // the first set has it, as in print
        studio::typeset::setSharedSymbolChars(chars);
    }
    // The interface's own text (bible icons, choosers): these fonts first for their characters.
    std::vector<std::wstring> wfiles;
    for (const auto& f : files) wfiles.push_back(w(f));
    std::vector<std::pair<std::uint32_t, std::uint32_t>> ranges;
    for (const auto& p : symbols_) for (const auto& g : p.glyphs) if (g.code) ranges.push_back({g.code, g.code});
    gfx_.setExtraFonts(wfiles, ranges);
    if (editor_.ready()) editor_.send(nlohmann::json{{"type", "symbols"}, {"fonts", symbolsJson()}}.dump());
    if (ws_ == Workspace::Typesetting && !ts_.book.empty()) SetTimer(hwnd(), 4 /* kTypesetTimer */, 400, nullptr);
    invalidate();
}

nlohmann::json StudioApp::symbolsJson() const {
    nlohmann::json a = nlohmann::json::array();
    for (const auto& p : symbols_) {
        // The stamp in the address, so a redrawn symbol isn't taken from the editor's cache.
        a.push_back({{"family", "NR Glyph " + glyph::slug(p.name)},
                     {"url", "https://symbols.nrstudio.localhost/" + p.font + "?v=" + std::to_string(std::hash<std::string>{}(symbolsStamp_))}});
    }
    return a;
}

std::string StudioApp::pickGlyphSymbol(const std::wstring& title) {
    (void)title;
    refreshSymbols();
    std::vector<cjui::MenuItem> items;
    std::vector<std::uint32_t> codes;
    for (const auto& p : symbols_) {
        std::vector<cjui::MenuItem> sub;
        for (const auto& g : p.glyphs) {
            codes.push_back(g.code);
            sub.push_back(cjui::MenuItem::item(w(glyph::utf8(g.code)) + L"   " + w(g.name), (UINT)codes.size()));
        }
        if (!sub.empty()) items.push_back(cjui::MenuItem::sub(w(p.name), sub));
    }
    if (items.empty()) {
        flash(L"No symbols yet: draw some in NorthRay Glyph and they appear here as you save.", 6);
        return {};
    }
    POINT pt;
    GetCursorPos(&pt);
    const UINT c = cjui::showMenu(hwnd(), items, pt, pal_);
    if (!c || c > codes.size()) return {};
    return glyph::utf8(codes[c - 1]);
}

}  // namespace nrs


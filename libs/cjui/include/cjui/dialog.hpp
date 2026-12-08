// A message box drawn in the app's own look (see dialog.cpp). Same arguments and answers as MessageBoxW.
#pragma once
#include <functional>

#include <windows.h>

#include <string>
#include <vector>

namespace cjui {

// Called with each text box a cjui dialog (askText) creates, so an app can add its own behaviour to it (Writing Studio: Ctrl+Backspace
// and key sounds, 0.182).
std::function<void(HWND)>& editHook();

int messageBox(HWND owner, const std::wstring& text, const std::wstring& title, UINT flags = MB_OK);

// The same box with buttons named for what they do (cjui, suite 0.170): `choices` left to right, then Cancel. Returns the
// index of the choice (`defaultChoice` for Enter), or -1 for Cancel or Esc.
int choiceBox(HWND owner, const std::wstring& text, const std::wstring& title, const std::vector<std::wstring>& choices,
              int defaultChoice = 0, UINT icon = MB_ICONQUESTION);

// The same box with a line to type in (0.91): returns true with `value` changed on OK (or Enter), false on Cancel (or Esc).
bool askText(HWND owner, const std::wstring& title, const std::wstring& text, std::wstring& value, const std::wstring& okLabel = L"OK");
// The same with buttons of its own (suite 0.239): `choices` left to right (the first for Enter), then Cancel. Returns the
// choice's index with `value` changed, or -1 for Cancel or Esc.
int askTextChoice(HWND owner, const std::wstring& title, const std::wstring& text, std::wstring& value, const std::vector<std::wstring>& choices);

// An import's preview (suite 0.220): a line of what it does, then a list to look through, each row with a tick box.
// Clicking a row (or Space on it) flips its tick; `tag` is a short word drawn as a chip ("New", "Replaced", "Rename?"),
// `detail` a second line, `warn` draws that line in the warning colour. `tickedMeans` and `untickedMeans` say what the
// tick does for a row whose tick isn't simply "include it" ("Rename", "Add as new"). `choices` are the buttons, then
// Cancel. Returns the choice's index, or -1; `rows[i].ticked` holds the ticks.
struct ReviewRow {
    std::wstring label, tag, detail;
    bool ticked = true, warn = false;
    std::wstring tickedMeans, untickedMeans;   // empty: ticked = include, unticked = leave out
};
int reviewBox(HWND owner, const std::wstring& title, const std::wstring& summary, std::vector<ReviewRow>& rows,
              const std::vector<std::wstring>& choices, int defaultChoice = 0);

// A colour picker (suite 0.226): a hue and saturation wheel, a brightness slider, the given swatches as real colours
// and a #RRGGBB box to type in. `automaticLabel` adds a button for "no colour of its own". Returns false on Cancel;
// otherwise `automatic` says whether that button was chosen, else `colour` holds the colour.
// Colours are "#RRGGBB".
struct ColourChoice {
    bool automatic = false;
    std::string colour = "#3B7DD8";
};
bool colourBox(HWND owner, const std::wstring& title, ColourChoice& choice, const std::vector<std::pair<std::wstring, std::string>>& swatches,
               const std::wstring& automaticLabel = {});

}  // namespace cjui

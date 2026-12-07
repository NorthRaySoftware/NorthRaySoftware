// NorthRay Conlang (0.1): the window. The Writing Studio library's languages down the side (by world, and books without
// one), and five pages for the chosen language: Sounds (the IPA chart, syllable shapes, classes, stress and spelling
// systems), Words (the dictionary, searched both ways, with each word's guide, problems, other spellings and tables),
// Generator (words and names that follow the language's rules), Grammar (inflection tables) and History (sound changes
// from the parent language). Every change is saved into the library at once; Writing Studio sees it there.
#pragma once
#include "cjui/mic.hpp"

#include "cjui/window.hpp"
#include "studio/conlang.hpp"
#include "studio/library.hpp"
#include "studio/phono.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace nrc {

// WM_COPYDATA from a second launch: its command line (UTF-16), "NRC1".
constexpr ULONG_PTR kOpenMessage = 0x3143524E;

class ConlangWindow : public cjui::AppWindow {
public:
    // command: --library "<folder>" --open <scope key> <language id> (Writing Studio's Open in NorthRay Conlang), or empty.
    bool create(HINSTANCE inst, int show, const std::wstring& command = {});
    void openFromCommand(const std::wstring& command);

protected:
    void drawFrame(float W, float H) override;
    bool onKeyDown(WPARAM vk, bool ctrl, bool shift) override;
    bool onWheel(float x, float y, float deltaLines) override;
    void onTimer(UINT_PTR id) override;
    void onSystemThemeChanged() override;
    LRESULT onMessage(UINT msg, WPARAM wp, LPARAM lp, bool& handled) override;
    void onDestroy() override;

private:
    // ---- the library (Writing Studio's)
    std::unique_ptr<studio::Library> lib_;
    std::string libFolder_, libError_;
    void openLibrary(const std::string& folder);
    void chooseLibrary();
    std::string studioLibraryFolder() const;

    // Where languages are kept: a world, or a book without one.
    struct Scope { std::string world, book, label; };
    std::vector<Scope> scopes() const;
    std::string keyOf(const Scope& s) const;
    std::string scopeKey_;        // the chosen scope's setting key
    std::string langId_;          // the chosen language
    std::string cachedRaw_;
    std::vector<studio::conlang::Language> cached_;
    const std::vector<studio::conlang::Language>& langs();   // the chosen scope's, read again when stored text changes
    const studio::conlang::Language* lang();
    // A change to the chosen language: read fresh, changed, saved (so Writing Studio's own changes aren't lost).
    void edit(const std::function<void(studio::conlang::Language&)>& change, const std::wstring& what = {});
    // The same, but first says which words the change would make break the language's rules, and asks (0.1.1).
    void editChecked(const std::function<void(studio::conlang::Language&)>& change, const std::wstring& what = {});
    void fillPronunciations();    // pronunciations read back from spellings (0.1.1)
    void suggestSoundsFromWords();
    void tryChange(int rule);     // one change (-1: all of them) on one word
    void editAll(const std::function<void(std::vector<studio::conlang::Language>&)>& change, const std::wstring& what = {});
    std::vector<std::pair<std::string, std::string>> undo_;   // (key, text before)
    void undo();
    void newLanguage();
    void renameLanguage();
    void deleteLanguage();

    // ---- pages
    enum class Page { Sounds, Words, Generator, Grammar, History };
    Page page_ = Page::Sounds;
    float scroll_ = 0, content_ = 0, sideScroll_ = 0, sideContent_ = 0, detailsScroll_ = 0, detailsContent_ = 0;
    cjui::Rect main_{}, details_{}, side_{};

    // Sounds
    std::string selSound_;
    void toggleSound(const std::string& ipa);
    void drawSounds(const cjui::Rect& r);
    void drawSoundDetails(const cjui::Rect& r);
    void playSound(const std::string& ipa);
    void chooseRecording(const std::string& ipa);
    void toggleRecording(const std::string& ipa);
    bool recording_ = false;
    cjui::MicRecorder mic_;
    float drawMicMeter(float x, float y, float w);
    // Play all (0.159): the words with recordings, one after another.
    std::vector<int> playQueue_;
    void playAllWords();
    void stopPlayAll();
    void nextWithoutRecording();
    std::string recordingFor_;

    // Words
    std::wstring search_;
    bool searchFocused_ = false;
    int selWord_ = -1;
    void drawWords(const cjui::Rect& r);
    void drawWordDetails(const cjui::Rect& r);
    void newWord();
    void editWordField(int index, int field);   // 0 word, 1 pronunciation, 2 meaning, 3 part, 4 notes
    void deleteWord(int index);
    bool matches(const studio::conlang::Word& w) const;

    // Generator
    int genMin_ = 1, genMax_ = 2;
    std::string genStart_, genEnd_;
    bool genNames_ = false, genSimilar_ = false;
    std::wstring tryWord_;
    std::uint32_t genSeed_ = 1;
    std::vector<studio::phono::Generated> generated_;
    void drawGenerator(const cjui::Rect& r);
    void runGenerator();

    // Grammar
    std::string selParadigm_;
    std::string sampleWord_;
    void drawGrammar(const cjui::Rect& r);
    void newParadigm();

    // History
    void drawHistory(const cjui::Rect& r);
    void makeDescendantWords();

    // ---- drawing helpers
    void drawTop(const cjui::Rect& r);
    void drawSide(const cjui::Rect& r);
    void drawTabs(const cjui::Rect& r);
    void drawSearch(const cjui::Rect& r);
    float chip(const std::string& id, float x, float y, const std::wstring& label, bool on, std::function<void()> act, const std::wstring& tip = {});
    float field(float x, float y, float w, const std::wstring& label, const std::wstring& value, const std::string& id, std::function<void()> edit);
    void applyTheme();
};

}  // namespace nrc

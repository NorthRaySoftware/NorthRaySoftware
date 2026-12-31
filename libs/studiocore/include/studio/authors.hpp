// Writing Studio 0.190: author profiles. Kept for the whole library (setting "author-profiles", JSON), each with the
// worlds that author writes. A book uses one (setting "book-author:<book>"); the profile fills in the book's Author
// and Pen name, and changing the profile updates every book that uses it. Portable and unit-tested.
#pragma once

#include "studio/library.hpp"

#include <string>
#include <vector>

namespace studio::authors {

struct Profile {
    std::string id;
    std::string name;        // the name on the book: a pen name, or the writer's own
    std::string legalName;   // the writer's own name, when the book carries a pen name ("" = the same)
    std::string bio;         // "About the author", a paragraph or two
    std::string photoBlob;   // a picture in objects/ ("" = none)
    std::string website;
    std::vector<Id> worlds;  // the worlds this author writes (none = not set)
    bool operator==(const Profile&) const = default;
};

std::vector<Profile> profiles(const Library& lib);
bool saveProfiles(Library& lib, const std::vector<Profile>& list);
const Profile* find(const std::vector<Profile>& list, const std::string& id);
std::string newId();

// The book's profile id ("" = none: the book keeps its own typed names).
std::string profileOf(const Library& lib, const Id& book);
// Gives the book this profile (or none with ""), and writes its names onto the book.
bool setProfile(Library& lib, const Id& book, const std::string& profileId);
// Writes a profile's names onto every book that uses it. Returns how many books changed.
int applyProfile(Library& lib, const Profile& p);
// The book's Author and Pen name from a profile: Author is the legal name (or the name), Pen name the name when it
// differs from the legal name.
void namesFor(const Profile& p, std::string& author, std::string& penName);

// For the chooser on a book: the profiles that write its world first (in their order), then the rest. `inWorld`
// says how many of the returned are the world's. An independent book: all of them, none counted as the world's.
std::vector<const Profile*> forBook(const std::vector<Profile>& list, const Id& worldId, size_t* inWorld = nullptr);
// The one author who writes `worldId`, for a new book there ("" when none or several).
std::string soleAuthorOf(const std::vector<Profile>& list, const Id& worldId);

// Profiles to make from the names books already carry (the shown name, with the legal name when there's a pen
// name), one per distinct name not already a profile, with the worlds those books are in. Nothing is saved.
std::vector<Profile> fromBooks(const Library& lib, const std::vector<Profile>& existing);
// After saving those, links each book whose shown name matches a profile and has none yet. Returns how many.
int linkBooksByName(Library& lib);

// "About the author" (0.190): a back-matter page from the book's profile, as editor JSON (the photo, the bio's
// paragraphs, the website). On when the profile has a bio, unless the book turns it off (setting "about-author:<book>"
// "0"). Typesetting, the ebook and the Word document add it after the book's own back matter.
inline constexpr const char* kAboutNode = "about-author";
bool aboutPageOn(const Library& lib, const Id& book);
bool setAboutPageOn(Library& lib, const Id& book, bool on);
std::string aboutDoc(const Profile& p);

}  // namespace studio::authors

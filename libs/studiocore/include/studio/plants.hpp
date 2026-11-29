// Writing Studio 0.117: set-ups and pay-offs. A set-up is a comment on the words that plant something ("the locked
// drawer"); a pay-off is a comment on the words that pay it off, naming its set-up. Which comments are which is kept per
// book (library setting "plants:<book>"); the comments themselves hold the place in the text, as any comment does, so
// they're never printed. Review › Set-ups lists each with its pay-offs, and says which are never paid off.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace studio::plants {

struct Mark {
    std::string role;   // "setup" or "payoff"
    std::string name;   // a set-up's name ("The locked drawer")
    std::string of;     // a pay-off's set-up (its comment id)
};
using Marks = std::map<std::string, Mark>;   // by comment id

Marks parse(const std::string& json);
std::string toJson(const Marks& marks);

// Where each comment is in the book: its place in manuscript order (lower is earlier); absent when the comment is gone.
using Places = std::map<std::string, int>;

struct Thread {
    std::string setup;                  // its comment id ("" when the set-up's comment is gone)
    std::string name;
    std::vector<std::string> payoffs;   // comment ids, in book order
    bool setupGone = false;             // pay-offs whose set-up was removed
    bool paid = false;                  // at least one pay-off
    bool early = false;                 // a pay-off comes before its set-up in the book
};
// Every set-up with its pay-offs: never paid off first, then paid off early, then the rest, each in book order; pay-offs
// whose set-up is gone come last, as one thread each. Comments no longer in the book are left out.
std::vector<Thread> threads(const Marks& marks, const Places& places);

}  // namespace studio::plants

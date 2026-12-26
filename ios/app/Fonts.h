// OmniMIDI's soundfont lists: files kept in the app's own folder, loaded on a queue of their own.
#pragma once
#import <Foundation/Foundation.h>
#include "../core/Bank.h"

struct FontLine { std::string name; bool on = true, xg = false, preload = false; int sb = -1, sp = -1, db = 0, dp = -1, lsb = 0; std::string error; };        // (name: a file in Documents/SoundFonts, or "*" and one of the app's own)
struct Fonts {
    enum { LISTS = 8 };
    /// active: the list that plays; edit: the one being looked at.
    static std::vector<FontLine> lists[LISTS]; static int active, edit; static std::vector<FontLine> &lines() { return lists[edit]; }
    static std::shared_ptr<FontList> now; static bool loading;
    /// Told on the main thread when the list plays or changes.
    static std::function<void()> changed;
    static void start(); static void save(); static void reload();
    /// Copies a file in, to the list being looked at; the error's words, or nothing. link: a file of the app's own, not to be copied.
    static NSString *import(NSURL *from, bool link = false);
    /// Deletes the app's copy when no list names it any more.
    static void drop(const FontLine &l);
    static NSString *folder(); static std::string path(const FontLine &l); static bool own(const FontLine &l) { return !l.name.empty() && l.name[0] == '*'; } static std::string shown(const FontLine &l) { return own(l) ? l.name.substr(1) : l.name; }
};

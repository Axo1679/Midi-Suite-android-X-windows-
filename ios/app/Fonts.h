// The soundfont list: files kept in the app's own folder, loaded on a queue of their own.
#pragma once
#import <Foundation/Foundation.h>
#include "../core/Bank.h"

struct FontLine { std::string name; bool on = true, xg = false, preload = false; std::string error; int64_t size = 0; };        // (name: a file in Documents/SoundFonts, or "*" and one of the app's own)
struct Fonts {
    static std::vector<FontLine> lines; static std::shared_ptr<FontList> now; static bool loading;
    /// Told on the main thread when the list plays or changes.
    static std::function<void()> changed;
    static void start(); static void save(); static void reload();
    /// Copies a file in; the error's words, or nothing.
    static NSString *import(NSURL *from);
    static NSString *folder(); static std::string path(const FontLine &l); static bool own(const FontLine &l) { return !l.name.empty() && l.name[0] == '*'; } static std::string shown(const FontLine &l) { return own(l) ? l.name.substr(1) : l.name; }
};

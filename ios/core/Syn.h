// What the Synthesia views are set to: a number for each of SynTable's rows. The port of the Android app's player/Syn.java.
#pragma once
#include "SynTable.h"
#include <string>
#include <vector>
struct Syn {
    std::vector<double> v = std::vector<double>(syn::ALL);
    Syn() { defaults(-1); }
    /// Of page p, or of all (-1).
    void defaults(int p);
    bool on(int i) const { return v[(size_t)i] != 0; } float f(int i) const { return (float)v[(size_t)i]; } int i(int k) const { return (int)v[(size_t)k]; }
    static double fit(const syn::Row &r, double x);
    /// Row r's value (of particle system n, from 0 on).
    void set(const syn::Row &r, int n, double x);
    /// Only what is not as usual.
    std::string save() const; void load(const std::string &s);
    /// Some particle system has something to show; and it comes from the notes.
    bool moves() const { for (int k = 0; k < syn::SYSTEMS; k++) if (v[(size_t)(syn::P_SPAWN + k * syn::EACH)] > 0) return true; return false; }
    bool byNotes() const { for (int k = 0; k < syn::SYSTEMS; k++) if (v[(size_t)(syn::P_SPAWN + k * syn::EACH)] > 1) return true; return false; }
};

// How many pictures to draw each time the screen can show one: fewer than one for a limit under the screen's rate, and more than one
// for a limit over it or for none (Unlimited), where all but the last are drawn without being shown.
#pragma once
#include <algorithm>
#include <cmath>

class Pace {
public:
    /// now: this showing's time; rate: the screen's. limit 0: one for each; under 0: as many as there is time for. The answer is 0, 1 or more.
    int due(double now, double rate, int limit) {
        if (limit != was || now <= last || now - last > 0.25) { was = limit; last = now; owed = 1; }
        else { owed += limit > 0 ? (now - last) * limit : 1; last = now; }
        if (limit < 0) { owed = 0; return 1000; }
        // (a hair early counts: the screen's clock is not exact)
        const int n = (int)(owed + 0.02); owed = std::min(1.0, std::max(-0.02, owed - n)); return std::min(n, limit > 0 ? std::max(1, (int)std::ceil(limit / rate) + 1) : 1);
    }
private:
    double last = -1, owed = 1; int was = 0;
};

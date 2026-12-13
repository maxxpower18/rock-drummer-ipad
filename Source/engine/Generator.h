// Rock Drummer - turns Part settings into the hits of one bar.
#pragma once

#include "DrumTypes.h"

#include <vector>

namespace rd
{

// A fill requested from a clip (fill note). start/end are beats inside the bar.
struct ManualFill
{
    bool valid = false;
    long long bar = 0;
    double start = 0.0;
    double end = 4.0;
    float intensity = 0.6f;
};

struct BarRequest
{
    const PartSettings* part = nullptr;
    int barInPart = 0;        // 0 = first bar of the Part
    long long absoluteBar = 0; // bar number in the song (varies humanize)
    double barLength = 4.0;   // in quarter notes
    const ManualFill* fillThisBar = nullptr;
    const ManualFill* fillPreviousBar = nullptr;
};

// Fills `out` with the hits of the requested bar, sorted by time.
// Deterministic: the same request always produces the same hits.
void generateBar (const BarRequest& request, std::vector<Hit>& out);

// True if the automatic fill settings put a fill in this bar of the Part.
bool autoFillInBar (const PartSettings& part, int barInPart);

// Beat (inside the bar) where an automatic fill starts.
double fillStartBeat (FillStart start, double barLength);

} // namespace rd

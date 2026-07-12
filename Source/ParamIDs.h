#pragma once

#include <juce_core/juce_core.h>

// Parameter IDs shared by the processor and editor.
// IDs are frozen once released: v1.0 IDs must never change, new parameters
// only ever append (so old sessions keep loading correctly).
namespace ids
{
    // v1.0 — retime
    constexpr auto retime    = "retime";     // bool: stretch to target tempo
    constexpr auto origbpm   = "origbpm";    // what the file was recorded at
    constexpr auto bpmmode   = "bpmmode";    // 0 = follow host, 1 = manual
    constexpr auto targetbpm = "targetbpm";  // manual target tempo
    constexpr auto timediv   = "timediv";    // 0 = half-time, 1 = normal, 2 = double-time

    // v1.0 — rekey
    constexpr auto rekey      = "rekey";      // bool: shift to target key
    constexpr auto origkey    = "origkey";    // 0..11 = C..B
    constexpr auto origmode   = "origmode";   // 0 = major, 1 = minor
    constexpr auto targetkey  = "targetkey";  // 0..11 = C..B
    constexpr auto targetmode = "targetmode"; // 0 = major, 1 = minor
    constexpr auto transpose = "transpose";  // extra semitones, advanced
    constexpr auto cents     = "cents";      // fine tune, advanced
    constexpr auto formant   = "formant";    // preserve vocal character

    // v1.0 — cleanup
    constexpr auto cleanup   = "cleanup";    // bool: master cleanup switch
    constexpr auto breath    = "breath";     // 0..100 % breath reduction
    constexpr auto depop     = "depop";      // bool: tame plosive thumps

    // v1.0 — output / alignment
    constexpr auto gain      = "gain";       // output trim dB
    constexpr auto leadin    = "leadin";     // pad pickup to whole bars
    constexpr auto hostsync  = "hostsync";   // play along with FL transport
    constexpr auto startbar  = "startbar";   // bar where the downbeat lands
}

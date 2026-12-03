#pragma once
namespace ui {
// Semantic colour of an element. The view maps these to the palette.
enum class Tone {
    Normal,
    Muted,    // secondary text
    Faint,    // placeholder or undetected
    Accent,   // in progress
    Good,     // at or above the alarm limit; electrodes OK
    Caution,  // below the alarm limit; suspect reading
    Alert,    // fault
};

}

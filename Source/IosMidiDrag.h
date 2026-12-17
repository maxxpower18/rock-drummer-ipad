#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

#if JUCE_IOS
// Native iPadOS UIDragInteraction overlay positioned over the "Drag Part to MIDI" button.
// Hold & drag drops a real .mid file (public.midi-audio) into Logic Pro for iPad, REM.DAW, Files, etc.
// Tapping invokes onTapFn (opens native Files export sheet as a fallback).
class IosMidiDragOverlay
{
public:
    IosMidiDragOverlay (juce::Component& targetButton,
                        std::function<juce::File()> createMidiFileFn,
                        std::function<void()> onTapFn);
    ~IosMidiDragOverlay();

    void updateBoundsAndVisibility (bool visible);
    bool isAttached() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
#endif

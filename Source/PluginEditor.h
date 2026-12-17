#pragma once

#include "PluginProcessor.h"
#include "IosMidiDrag.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>
#include <optional>

class RockDrummerLookAndFeel : public juce::LookAndFeel_V4
{
public:
    RockDrummerLookAndFeel();

#if JUCE_IOS
    juce::Component* getParentComponentForMenuOptions (const juce::PopupMenu::Options& options) override;
#endif

    static const juce::Colour background, panel, panelLight, accent, playing, text, textDim;
};

// A button you can drag out of the plugin: drops a MIDI file into the DAW
class DragToMidiButton : public juce::TextButton
{
public:
    DragToMidiButton() : juce::TextButton ("Drag Part to MIDI") {}

    std::function<juce::File()> createFile;
    bool wasDragged() const { return dragStarted; }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragStarted = false;
        juce::TextButton::mouseDown (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        juce::TextButton::mouseDrag (e);
        if (! dragStarted && e.getDistanceFromDragStart() > 6 && createFile)
        {
            dragStarted = true;
            const auto file = createFile();
            if (file.existsAsFile())
                juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
        }
    }

private:
    bool dragStarted = false;
};

class RockDrummerEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit RockDrummerEditor (RockDrummerProcessor&);
    ~RockDrummerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;

private:
    static constexpr int kDesignWidth = 1080;
    static constexpr int kDesignHeight = 720;
    static constexpr float kMinIosScale = 0.72f;

    struct Canvas : public juce::Component
    {
        std::function<void (juce::Graphics&)> onPaint;
        void paint (juce::Graphics& g) override
        {
            if (onPaint)
                onPaint (g);
        }
    };

#if JUCE_IOS
    struct ScrollViewport : public juce::Viewport
    {
        std::function<void()> onScroll;
        void visibleAreaChanged (const juce::Rectangle<int>&) override
        {
            if (onScroll)
                onScroll();
        }
    };
#endif

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
    };

    void paintCanvas (juce::Graphics&);
    void layoutCanvas();
    juce::File renderSelectedPartToTempMidi() const;
    void exportSelectedPartMidi();
    void syncIosDragOverlay (bool force = false);
    void timerCallback() override;

    void selectPart (int index);
    void loadPartIntoControls();
    void commit(); // send `current` to the processor
    void rebuildStyleDependentMenus();
    void refreshPartButtons();
    void refreshSequencerButtons();
    void showKitMap();
    void closeKitMap();
    void updateKitButton();
    void updateVariationLabel();

    void setupKnob (Knob& k, const juce::String& name, std::function<void (float)> onChange);
    void setupCombo (juce::ComboBox& box, juce::Label& label, const juce::String& name,
                     int count, const char* (*nameFn) (int), std::function<void (int)> onChange);

    RockDrummerProcessor& processor;
    RockDrummerLookAndFeel laf;
#if JUCE_IOS
    ScrollViewport viewport;
    juce::Component viewportContent;
#endif
    Canvas canvas;

    int selected = 1;
    rd::PartSettings current;
    std::optional<rd::PartSettings> clipboard;
    int lastPlaying = -2;
    bool lastFillHeld = false;
    int lastGeneration = -1;

    // Header
    juce::ToggleButton auditionButton { "Audition selected Part (plays without clips)" };
    juce::TextButton kitMapButton { "Kit Map..." };
    juce::Label statusLabel;

    // Part list
    std::array<juce::TextButton, rd::kNumParts> partButtons;
    juce::TextEditor nameEditor;
    juce::Label clipNoteLabel;
    juce::TextButton copyButton { "Copy" }, pasteButton { "Paste" };
    DragToMidiButton dragButton;

    // Drummer section
    juce::ComboBox styleBox, drummerBox, patternBox;
    juce::Label styleLabel, drummerLabel, patternLabel, drummerDescription;
    juce::Label variationTitle, variationLabel;
    juce::TextButton prevVariationButton { "<" }, nextVariationButton { ">" };

    // Groove section
    Knob complexityKnob, humanizeKnob, dynamicsKnob;
    juce::ComboBox timeBox, feelBox, backbeatBox;
    juce::Label piecesLabel;
    std::array<juce::TextButton, 5> pieceButtons;
    juce::Label timeLabel, feelLabel, backbeatLabel;

    // Fills section
    juce::ComboBox fillEveryBox, fillStartBox;
    juce::Label fillEveryLabel, fillStartLabel;
    Knob fillIntensityKnob, fillComplexityKnob;
    juce::Slider lengthSlider;
    juce::Label lengthLabel;
    juce::ToggleButton crashStartButton { "Crash at Part start" }, crashAfterFillButton { "Crash after fills" };
    juce::ToggleButton endingButton { "Ending hit when the last clip ends" };

    // Sequencer section
    juce::ToggleButton seqEnableButton { "Use my kick & snare" };
    std::array<juce::TextButton, 16> kickSteps, snareSteps;
    juce::Label kickRowLabel, snareRowLabel;
    juce::TextButton seqFromPatternButton { "Copy from pattern" }, seqClearButton { "Clear" };

    juce::Label helpLabel;
    std::unique_ptr<juce::Component> kitPanel;
    std::unique_ptr<juce::FileChooser> midiExportChooser;
#if JUCE_IOS
    std::unique_ptr<IosMidiDragOverlay> midiDragOverlay;
    bool lastOverlayAllowed = false;
#endif

    // Section rectangles (for painting)
    juce::Rectangle<int> headerArea, partsArea, drummerArea, grooveArea, fillsArea, seqArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RockDrummerEditor)
};

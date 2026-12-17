#include "PluginEditor.h"

#include "KitPresets.h"
#include "engine/Library.h"

#include <atomic>
#include <cmath>

// ---------------------------------------------------------------------------
// Look and feel

const juce::Colour RockDrummerLookAndFeel::background { 0xff17181c };
const juce::Colour RockDrummerLookAndFeel::panel { 0xff22242b };
const juce::Colour RockDrummerLookAndFeel::panelLight { 0xff2e313a };
const juce::Colour RockDrummerLookAndFeel::accent { 0xffff7a2f };
const juce::Colour RockDrummerLookAndFeel::playing { 0xff35c76f };
const juce::Colour RockDrummerLookAndFeel::text { 0xffe8e8ea };
const juce::Colour RockDrummerLookAndFeel::textDim { 0xff9a9ca5 };

RockDrummerLookAndFeel::RockDrummerLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, background);
    setColour (juce::Label::textColourId, text);
    setColour (juce::ComboBox::backgroundColourId, panelLight);
    setColour (juce::ComboBox::outlineColourId, panelLight.brighter (0.15f));
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::arrowColourId, accent);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.8f));
    setColour (juce::TextButton::buttonColourId, panelLight);
    setColour (juce::TextButton::buttonOnColourId, accent);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    setColour (juce::ToggleButton::textColourId, text);
    setColour (juce::ToggleButton::tickColourId, accent);
    setColour (juce::ToggleButton::tickDisabledColourId, textDim);
    setColour (juce::Slider::rotarySliderFillColourId, accent);
    setColour (juce::Slider::rotarySliderOutlineColourId, panelLight);
    setColour (juce::Slider::thumbColourId, accent);
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::backgroundColourId, panelLight);
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::TextEditor::outlineColourId, panelLight.brighter (0.15f));
    setColour (juce::TextEditor::focusedOutlineColourId, accent);
    setColour (juce::CaretComponent::caretColourId, accent);
}

#if JUCE_IOS
juce::Component* RockDrummerLookAndFeel::getParentComponentForMenuOptions (const juce::PopupMenu::Options& options)
{
    if (auto* target = options.getTargetComponent())
        return target->getTopLevelComponent();
    return juce::LookAndFeel_V4::getParentComponentForMenuOptions (options);
}
#endif

// ---------------------------------------------------------------------------
// Kit map pop-up

namespace
{
// Full-window panel: one row per drum (note + play button) and named presets
class KitMapPanel : public juce::Component
{
public:
    KitMapPanel (RockDrummerProcessor& p, std::function<void()> closeFn)
        : processor (p), onClose (std::move (closeFn))
    {
        const auto map = processor.getNoteMap();
        for (int v = 0; v < rd::NumVoices; ++v)
        {
            auto& label = labels[(size_t) v];
            label.setText (rd::voiceName (v), juce::dontSendNotification);
            addAndMakeVisible (label);

            auto& s = sliders[(size_t) v];
            s.setSliderStyle (juce::Slider::IncDecButtons);
            s.setViewportIgnoreDragFlag (true);
            s.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 100, 24);
            s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            s.setRange (0, 127, 1);
            s.textFromValueFunction = [] (double value)
            {
                const int n = (int) value;
                return RockDrummerProcessor::noteName (n) + "  (" + juce::String (n) + ")";
            };
            s.valueFromTextFunction = [] (const juce::String& t)
            {
                return (double) juce::jlimit (0, 127, t.retainCharacters ("0123456789").getIntValue());
            };
            s.setValue (map[(size_t) v], juce::dontSendNotification);
            s.onValueChange = [this, v]
            {
                push();
                processor.playTestNote ((int) sliders[(size_t) v].getValue());
            };
            addAndMakeVisible (s);

            auto& play = playButtons[(size_t) v];
            play.setButtonText (juce::CharPointer_UTF8 ("\xe2\x96\xb6"));
            play.setTooltip ("Play this drum on your kit");
            play.onClick = [this, v] { processor.playTestNote ((int) sliders[(size_t) v].getValue()); };
            addAndMakeVisible (play);
        }

        presetLabel.setText ("Kit map presets", juce::dontSendNotification);
        presetLabel.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
        addAndMakeVisible (presetLabel);

        presetBox.setTextWhenNothingSelected ("Load a preset...");
        presetBox.onChange = [this] { loadSelected(); };
        addAndMakeVisible (presetBox);

        saveLabel.setText ("Save the current map as:", juce::dontSendNotification);
        saveLabel.setColour (juce::Label::textColourId, RockDrummerLookAndFeel::textDim);
        addAndMakeVisible (saveLabel);

        nameEditor.setText (processor.getKitName(), false);
        nameEditor.setTextToShowWhenEmpty ("Preset name, e.g. Acuff Kit", RockDrummerLookAndFeel::textDim);
        nameEditor.onReturnKey = [this] { saveCurrent(); };
        addAndMakeVisible (nameEditor);

        saveButton.onClick = [this] { saveCurrent(); };
        addAndMakeVisible (saveButton);

        deleteButton.onClick = [this] { deleteSelected(); };
        addAndMakeVisible (deleteButton);

#if JUCE_IOS
        exportButton.onClick = [this] { exportPresetFile(); };
        importButton.onClick = [this] { importPresetFile(); };
        addAndMakeVisible (exportButton);
        addAndMakeVisible (importButton);
#else
        folderButton.onClick = [] { KitPresets::folder().createDirectory(); KitPresets::folder().revealToUser(); };
        addAndMakeVisible (folderButton);
#endif

        velocityLabel.setText ("Velocity range (for kits that are too quiet or too loud)", juce::dontSendNotification);
        velocityLabel.setColour (juce::Label::textColourId, RockDrummerLookAndFeel::textDim);
        addAndMakeVisible (velocityLabel);
        int lo = 1, hi = 127;
        processor.getVelocityRange (lo, hi);
        for (auto* pair : { &velMinRow, &velMaxRow })
        {
            const bool isMin = pair == &velMinRow;
            pair->label.setText (isMin ? "Softest" : "Hardest", juce::dontSendNotification);
            addAndMakeVisible (pair->label);
            pair->slider.setSliderStyle (juce::Slider::LinearHorizontal);
            pair->slider.setViewportIgnoreDragFlag (true);
            pair->slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 22);
            pair->slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            pair->slider.setRange (1, 127, 1);
            pair->slider.setValue (isMin ? lo : hi, juce::dontSendNotification);
            pair->slider.onValueChange = [this, isMin] { pushVelocity (isMin); };
            addAndMakeVisible (pair->slider);
        }

        status.setColour (juce::Label::textColourId, RockDrummerLookAndFeel::playing);
        status.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (status);

#if JUCE_IOS
        hint.setText ("Tap a drum's play button (or change its note) to hear it through your kit. "
                      "Load Rock Drummer as a MIDI FX before your drum kit, or route MIDI to your drum track.",
                      juce::dontSendNotification);
#else
        hint.setText ("Click a drum's play button (or change its note) to hear it through your kit. "
                      "The Drums track must be receiving MIDI from this track.",
                      juce::dontSendNotification);
#endif
        hint.setColour (juce::Label::textColourId, RockDrummerLookAndFeel::textDim);
        hint.setJustificationType (juce::Justification::topLeft);
        hint.setMinimumHorizontalScale (1.0f);
        addAndMakeVisible (hint);

        doneButton.onClick = [this] { if (onClose) onClose(); };
        addAndMakeVisible (doneButton);

        refreshPresetList();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.6f));
        g.setColour (RockDrummerLookAndFeel::panel);
        g.fillRoundedRectangle (card.toFloat(), 10.0f);
        g.setColour (RockDrummerLookAndFeel::accent);
        g.drawRoundedRectangle (card.toFloat(), 10.0f, 1.0f);
        g.setFont (juce::Font (juce::FontOptions (20.0f, juce::Font::bold)));
        g.drawText ("KIT MAP", card.reduced (20, 0).withHeight (50), juce::Justification::centredLeft);
        g.setColour (RockDrummerLookAndFeel::textDim);
        g.setFont (juce::Font (juce::FontOptions (14.0f)));
        g.drawText ("Which note each drum sends (match your drum kit)",
                    card.reduced (20, 0).withHeight (50).withTrimmedLeft (110), juce::Justification::centredLeft);
    }

    void resized() override
    {
        const int cardW = juce::jmin (820, juce::jmax (520, getWidth() - 24));
        const int cardH = juce::jmin (560, juce::jmax (380, getHeight() - 24));
        card = getLocalBounds().withSizeKeepingCentre (cardW, cardH);
        auto r = card.reduced (20);
        r.removeFromTop (40);

        auto bottom = r.removeFromBottom (32);
        doneButton.setBounds (bottom.removeFromRight (110));

        const int leftW = juce::jmin (440, r.getWidth() * 56 / 100);
        auto left = r.removeFromLeft (leftW);
        const int rowH = juce::jmax (22, juce::jmin (32, left.getHeight() / rd::NumVoices));
        for (int v = 0; v < rd::NumVoices; ++v)
        {
            auto row = left.removeFromTop (rowH).reduced (0, 2);
            labels[(size_t) v].setBounds (row.removeFromLeft (juce::jmin (130, leftW / 3)));
            playButtons[(size_t) v].setBounds (row.removeFromRight (40));
            row.removeFromRight (8);
            sliders[(size_t) v].setBounds (row);
        }

        r.removeFromLeft (juce::jmin (30, r.getWidth() / 12));
        presetLabel.setBounds (r.removeFromTop (26));
        presetBox.setBounds (r.removeFromTop (30));
        r.removeFromTop (6);
        deleteButton.setBounds (r.removeFromTop (28).removeFromLeft (150));
        r.removeFromTop (22);
        saveLabel.setBounds (r.removeFromTop (24));
        nameEditor.setBounds (r.removeFromTop (30));
        r.removeFromTop (6);
        auto saveRow = r.removeFromTop (28);
        saveButton.setBounds (saveRow.removeFromLeft (100));
        saveRow.removeFromLeft (8);
#if JUCE_IOS
        const int halfW = (saveRow.getWidth() - 6) / 2;
        exportButton.setBounds (saveRow.removeFromLeft (halfW));
        saveRow.removeFromLeft (6);
        importButton.setBounds (saveRow);
#else
        folderButton.setBounds (saveRow);
#endif
        r.removeFromTop (14);
        velocityLabel.setBounds (r.removeFromTop (24));
        for (auto* row : { &velMinRow, &velMaxRow })
        {
            auto line = r.removeFromTop (30);
            row->label.setBounds (line.removeFromLeft (70));
            row->slider.setBounds (line);
        }
        r.removeFromTop (6);
        status.setBounds (r.removeFromTop (44));
        hint.setBounds (r.removeFromTop (80));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! card.contains (e.getPosition()) && onClose)
            onClose(); // click outside the card closes the panel
    }

private:
    void push()
    {
        rd::NoteMap m {};
        for (int v = 0; v < rd::NumVoices; ++v)
            m[(size_t) v] = (int) sliders[(size_t) v].getValue();
        processor.setNoteMap (m);
    }

    void pushVelocity (bool minChanged)
    {
        int lo = (int) velMinRow.slider.getValue();
        int hi = (int) velMaxRow.slider.getValue();
        if (lo > hi)
        {
            if (minChanged)
                velMaxRow.slider.setValue (hi = lo, juce::dontSendNotification);
            else
                velMinRow.slider.setValue (lo = hi, juce::dontSendNotification);
        }
        processor.setVelocityRange (lo, hi);
    }

    void setVelocity (int lo, int hi)
    {
        velMinRow.slider.setValue (lo, juce::dontSendNotification);
        velMaxRow.slider.setValue (hi, juce::dontSendNotification);
        processor.setVelocityRange (lo, hi);
    }

    void setSliders (const rd::NoteMap& m)
    {
        for (int v = 0; v < rd::NumVoices; ++v)
            sliders[(size_t) v].setValue (m[(size_t) v], juce::dontSendNotification);
        push();
    }

    void refreshPresetList()
    {
        presets = KitPresets::list();
        presetBox.clear (juce::dontSendNotification);
        presetBox.addItem ("General MIDI (built-in)", 1);
        if (! presets.isEmpty())
            presetBox.addSectionHeading ("Your presets");
        for (int i = 0; i < presets.size(); ++i)
            presetBox.addItem (presets[i], i + 2);

        const auto current = processor.getKitName();
        const int idx = presets.indexOf (current);
        if (idx >= 0)
            presetBox.setSelectedId (idx + 2, juce::dontSendNotification);
        deleteButton.setEnabled (idx >= 0);
        deleteArmed = false;
        deleteButton.setButtonText ("Delete preset");
    }

    void loadSelected()
    {
        const int id = presetBox.getSelectedId();
        if (id == 1)
        {
            setSliders (rd::defaultNoteMap());
            setVelocity (1, 127);
            processor.setKitName ("General MIDI");
            nameEditor.setText ("", false);
            status.setText ("Loaded General MIDI.", juce::dontSendNotification);
        }
        else if (id >= 2)
        {
            const auto name = presets[id - 2];
            rd::NoteMap m {};
            int lo = 1, hi = 127;
            if (KitPresets::load (name, m, lo, hi))
            {
                setSliders (m);
                setVelocity (lo, hi);
                processor.setKitName (name);
                nameEditor.setText (name, false);
                status.setText ("Loaded \"" + name + "\".", juce::dontSendNotification);
            }
            else
            {
                status.setText ("Couldn't read that preset.", juce::dontSendNotification);
            }
        }
        deleteButton.setEnabled (id >= 2);
        deleteArmed = false;
        deleteButton.setButtonText ("Delete preset");
    }

    void saveCurrent()
    {
        const auto name = nameEditor.getText().trim();
        if (name.isEmpty())
        {
            status.setText ("Type a name for the preset first.", juce::dontSendNotification);
            return;
        }
        const bool replaced = KitPresets::exists (name);
        int lo = 1, hi = 127;
        processor.getVelocityRange (lo, hi);
        if (KitPresets::save (name, processor.getNoteMap(), lo, hi))
        {
            processor.setKitName (name);
            refreshPresetList();
            status.setText ((replaced ? "Updated \"" : "Saved \"") + name + "\".", juce::dontSendNotification);
        }
        else
        {
            status.setText ("Couldn't save the preset.", juce::dontSendNotification);
        }
    }

    void deleteSelected()
    {
        const int id = presetBox.getSelectedId();
        if (id < 2)
            return;
        if (! deleteArmed)
        {
            deleteArmed = true;
            deleteButton.setButtonText ("Click again to delete");
            return;
        }
        const auto name = presets[id - 2];
        KitPresets::remove (name);
        refreshPresetList();
        status.setText ("Deleted \"" + name + "\".", juce::dontSendNotification);
    }

#if JUCE_IOS
    void exportPresetFile()
    {
        auto name = nameEditor.getText().trim();
        if (name.isEmpty())
            name = processor.getKitName().trim();
        if (name.isEmpty())
            name = "RockDrummerKit";

        int lo = 1, hi = 127;
        processor.getVelocityRange (lo, hi);
        const auto tempFile = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                  .getChildFile ("Rock Drummer")
                                  .getChildFile (juce::File::createLegalFileName (name) + ".rdkit");
        if (! KitPresets::saveToFile (tempFile, name, processor.getNoteMap(), lo, hi))
        {
            status.setText ("Couldn't prepare preset for export.", juce::dontSendNotification);
            return;
        }

        juce::Component::SafePointer<KitMapPanel> safe (this);
        fileChooser = std::make_unique<juce::FileChooser> ("Export Kit Preset", tempFile, "*.rdkit");
        fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                                  [safe, name] (const juce::FileChooser& fc)
                                  {
                                      if (safe == nullptr)
                                          return;
                                      if (fc.getURLResult().isEmpty() && ! fc.getResult().exists())
                                          return;
                                      safe->status.setText ("Exported \"" + name + "\".", juce::dontSendNotification);
                                  });
    }

    void importPresetFile()
    {
        juce::Component::SafePointer<KitMapPanel> safe (this);
        fileChooser = std::make_unique<juce::FileChooser> ("Import Kit Preset", juce::File(), "*.rdkit");
        fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [safe] (const juce::FileChooser& fc)
                                  {
                                      if (safe == nullptr)
                                          return;
                                      const auto url = fc.getURLResult();
                                      if (url.isEmpty())
                                          return;

                                      auto stream = url.createInputStream (
                                          juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress));
                                      if (stream == nullptr)
                                      {
                                          safe->status.setText ("Couldn't open that preset file.", juce::dontSendNotification);
                                          return;
                                      }

                                      const auto xmlText = stream->readEntireStreamAsString();
                                      const auto fallback = juce::File (url.getFileName()).getFileNameWithoutExtension();
                                      juce::String importedName;
                                      rd::NoteMap m {};
                                      int lo = 1, hi = 127;
                                      if (! KitPresets::loadFromXmlString (xmlText, fallback, importedName, m, lo, hi))
                                      {
                                          safe->status.setText ("Not a valid .rdkit preset file.", juce::dontSendNotification);
                                          return;
                                      }

                                      safe->setSliders (m);
                                      safe->setVelocity (lo, hi);
                                      if (importedName.isNotEmpty())
                                      {
                                          KitPresets::save (importedName, m, lo, hi);
                                          safe->processor.setKitName (importedName);
                                          safe->nameEditor.setText (importedName, false);
                                      }
                                      safe->refreshPresetList();
                                      safe->status.setText ("Imported \"" + importedName + "\".", juce::dontSendNotification);
                                  });
    }
#endif

    RockDrummerProcessor& processor;
    std::function<void()> onClose;
    juce::Rectangle<int> card;

    std::array<juce::Label, rd::NumVoices> labels;
    std::array<juce::Slider, rd::NumVoices> sliders;
    std::array<juce::TextButton, rd::NumVoices> playButtons;

    juce::StringArray presets;
    juce::Label presetLabel, saveLabel, status, hint;
    juce::ComboBox presetBox;
    struct SliderRow
    {
        juce::Label label;
        juce::Slider slider;
    } velMinRow, velMaxRow;
    juce::Label velocityLabel;
    juce::TextEditor nameEditor;
    juce::TextButton saveButton { "Save" }, deleteButton { "Delete preset" },
        folderButton { "Show presets folder" }, exportButton { "Export..." }, importButton { "Import..." },
        doneButton { "Done" };
    std::unique_ptr<juce::FileChooser> fileChooser;
    bool deleteArmed = false;
};
} // namespace

// ---------------------------------------------------------------------------
// Editor

RockDrummerEditor::RockDrummerEditor (RockDrummerProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&laf);

    canvas.onPaint = [this] (juce::Graphics& g) { paintCanvas (g); };
#if JUCE_IOS
    viewportContent.addAndMakeVisible (canvas);
    viewport.setViewedComponent (&viewportContent, false);
    viewport.setScrollBarsShown (true, true, true, true);
    viewport.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::nonHover);
    viewport.onScroll = [this] { syncIosDragOverlay (true); };
    addAndMakeVisible (viewport);
#else
    addAndMakeVisible (canvas);
#endif

    // ---- Header
    auditionButton.onClick = [this] { processor.setAudition (auditionButton.getToggleState()); };
    canvas.addAndMakeVisible (auditionButton);
    kitMapButton.onClick = [this] { showKitMap(); };
    canvas.addAndMakeVisible (kitMapButton);
    statusLabel.setJustificationType (juce::Justification::centredRight);
    canvas.addAndMakeVisible (statusLabel);

    // ---- Parts
    for (int i = 0; i < rd::kNumParts; ++i)
    {
        auto& b = partButtons[(size_t) i];
        b.onClick = [this, i] { selectPart (i); };
        b.setConnectedEdges (juce::Button::ConnectedOnTop | juce::Button::ConnectedOnBottom);
        canvas.addAndMakeVisible (b);
    }
    nameEditor.onTextChange = [this]
    {
        processor.setPartName (selected, nameEditor.getText());
        refreshPartButtons();
    };
    canvas.addAndMakeVisible (nameEditor);
    clipNoteLabel.setColour (juce::Label::textColourId, RockDrummerLookAndFeel::textDim);
    clipNoteLabel.setFont (juce::Font (juce::FontOptions (13.0f)));
    canvas.addAndMakeVisible (clipNoteLabel);
    copyButton.onClick = [this] { clipboard = current; };
    pasteButton.onClick = [this]
    {
        if (clipboard)
        {
            current = *clipboard;
            commit();
            loadPartIntoControls();
        }
    };
    canvas.addAndMakeVisible (copyButton);
    canvas.addAndMakeVisible (pasteButton);

    // ---- Drummer
    for (const auto& s : rd::library())
        styleBox.addItem (s.name, styleBox.getNumItems() + 1);
    styleBox.onChange = [this]
    {
        current.style = styleBox.getSelectedItemIndex();
        current.drummer = 0;
        current.pattern = 0;
        current.timeMode = rd::TimeMode::Auto;
        timeBox.setSelectedItemIndex (0, juce::dontSendNotification);
        rebuildStyleDependentMenus();
        commit();
    };
    drummerBox.onChange = [this]
    {
        current.drummer = juce::jmax (0, drummerBox.getSelectedItemIndex());
        current.timeMode = rd::TimeMode::Auto;
        timeBox.setSelectedItemIndex (0, juce::dontSendNotification);
        rebuildStyleDependentMenus();
        commit();
    };
    patternBox.onChange = [this]
    {
        current.pattern = juce::jmax (0, patternBox.getSelectedId() - 1);
        current.timeMode = rd::TimeMode::Auto; // hear the pattern as written (floor tom, ride...)
        timeBox.setSelectedItemIndex (0, juce::dontSendNotification);
        commit();
    };
    const std::pair<juce::Label*, const char*> drummerLabels[] = { { &styleLabel, "Style" },
                                                                   { &drummerLabel, "Drummer" },
                                                                   { &patternLabel, "Pattern" } };
    for (const auto& pair : drummerLabels)
    {
        pair.first->setText (pair.second, juce::dontSendNotification);
        pair.first->setColour (juce::Label::textColourId, RockDrummerLookAndFeel::textDim);
        canvas.addAndMakeVisible (*pair.first);
    }
    canvas.addAndMakeVisible (styleBox);
    canvas.addAndMakeVisible (drummerBox);
    canvas.addAndMakeVisible (patternBox);
    drummerDescription.setJustificationType (juce::Justification::topLeft);
    drummerDescription.setColour (juce::Label::textColourId, RockDrummerLookAndFeel::textDim);
    canvas.addAndMakeVisible (drummerDescription);
    variationTitle.setText ("Variation", juce::dontSendNotification);
    variationTitle.setColour (juce::Label::textColourId, RockDrummerLookAndFeel::textDim);
    canvas.addAndMakeVisible (variationTitle);
    variationLabel.setJustificationType (juce::Justification::centred);
    canvas.addAndMakeVisible (variationLabel);
    prevVariationButton.setTooltip ("Previous variation");
    nextVariationButton.setTooltip ("Next variation: same pattern, different kick placement, ghost notes, hats and fills");
    prevVariationButton.onClick = [this]
    {
        current.seed = current.seed > 1 ? current.seed - 1 : 1;
        updateVariationLabel();
        commit();
    };
    nextVariationButton.onClick = [this]
    {
        current.seed = juce::jmin<uint32_t> (current.seed + 1, 999);
        updateVariationLabel();
        commit();
    };
    canvas.addAndMakeVisible (prevVariationButton);
    canvas.addAndMakeVisible (nextVariationButton);

    // ---- Groove
    setupKnob (complexityKnob, "Complexity", [this] (float v) { current.complexity = v; commit(); });
    setupKnob (humanizeKnob, "Humanize", [this] (float v) { current.humanize = v; commit(); });
    setupKnob (dynamicsKnob, "Dynamics", [this] (float v) { current.dynamics = v; commit(); });
    setupCombo (timeBox, timeLabel, "Hi-hat / cymbal", (int) rd::TimeMode::Count, rd::timeModeName,
                [this] (int i) { current.timeMode = (rd::TimeMode) i; commit(); });
    setupCombo (feelBox, feelLabel, "Feel", (int) rd::Feel::Count, rd::feelName,
                [this] (int i) { current.feel = (rd::Feel) i; commit(); });
    setupCombo (backbeatBox, backbeatLabel, "Backbeat", (int) rd::Backbeat::Count, rd::backbeatName,
                [this] (int i) { current.backbeat = (rd::Backbeat) i; commit(); });

    // ---- Fills
    setupCombo (fillEveryBox, fillEveryLabel, "Fills", (int) rd::FillEvery::Count, rd::fillEveryName,
                [this] (int i) { current.fillEvery = (rd::FillEvery) i; commit(); });
    setupCombo (fillStartBox, fillStartLabel, "Fill starts on", (int) rd::FillStart::Count, rd::fillStartName,
                [this] (int i) { current.fillStart = (rd::FillStart) i; commit(); });
    setupKnob (fillIntensityKnob, "Intensity", [this] (float v) { current.fillIntensity = v; commit(); });
    setupKnob (fillComplexityKnob, "Complexity", [this] (float v) { current.fillComplexity = v; commit(); });

    lengthSlider.setSliderStyle (juce::Slider::IncDecButtons);
    lengthSlider.setViewportIgnoreDragFlag (true);
    lengthSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 70, 24);
    lengthSlider.setRange (1, 64, 1);
    lengthSlider.setTextValueSuffix (" bars");
    lengthSlider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    lengthSlider.onValueChange = [this] { current.lengthBars = (int) lengthSlider.getValue(); commit(); };
    canvas.addAndMakeVisible (lengthSlider);
    lengthLabel.setText ("Part length (bigger fill at the end)", juce::dontSendNotification);
    lengthLabel.setColour (juce::Label::textColourId, RockDrummerLookAndFeel::textDim);
    canvas.addAndMakeVisible (lengthLabel);

    crashStartButton.onClick = [this] { current.crashOnStart = crashStartButton.getToggleState(); commit(); };
    crashAfterFillButton.onClick = [this] { current.crashAfterFill = crashAfterFillButton.getToggleState(); commit(); };
    endingButton.setTooltip ("Crash + kick on the downbeat after this Part's clip ends, if no other clip follows");
    endingButton.onClick = [this] { current.endingHit = endingButton.getToggleState(); commit(); };
    canvas.addAndMakeVisible (endingButton);

    piecesLabel.setText ("Plays", juce::dontSendNotification);
    piecesLabel.setColour (juce::Label::textColourId, RockDrummerLookAndFeel::textDim);
    canvas.addAndMakeVisible (piecesLabel);
    for (int i = 0; i < 5; ++i)
    {
        const auto bit = (uint8_t) (1u << i);
        auto& b = pieceButtons[(size_t) i];
        b.setButtonText (rd::pieceName (bit));
        b.setClickingTogglesState (true);
        b.setTooltip ("Switch this part of the kit on or off for this Part");
        b.onClick = [this, i, bit]
        {
            const bool on = pieceButtons[(size_t) i].getToggleState();
            current.pieces = (uint8_t) (on ? (current.pieces | bit) : (current.pieces & ~bit));
            commit();
        };
        canvas.addAndMakeVisible (b);
    }

    dragButton.setViewportIgnoreDragFlag (true);
    dragButton.setTooltip ("Drag onto your Drums track to get this Part as an editable MIDI clip "
                           "(Part length in bars). Click or tap to save the file instead.");
    dragButton.createFile = [this] { return renderSelectedPartToTempMidi(); };
    dragButton.onClick = [this]
    {
        if (dragButton.wasDragged())
            return;
        exportSelectedPartMidi();
    };
    canvas.addAndMakeVisible (dragButton);
    canvas.addAndMakeVisible (crashStartButton);
    canvas.addAndMakeVisible (crashAfterFillButton);

    // ---- Sequencer
    seqEnableButton.onClick = [this] { current.seqEnabled = seqEnableButton.getToggleState(); commit(); };
    canvas.addAndMakeVisible (seqEnableButton);
    for (int i = 0; i < 16; ++i)
    {
        for (auto* row : { &kickSteps, &snareSteps })
        {
            auto& b = (*row)[(size_t) i];
            b.setClickingTogglesState (true);
            b.setColour (juce::TextButton::buttonColourId,
                         (i / 4) % 2 == 0 ? RockDrummerLookAndFeel::panelLight
                                          : RockDrummerLookAndFeel::panelLight.brighter (0.12f));
            const bool isKick = row == &kickSteps;
            b.onClick = [this, i, isKick]
            {
                auto& mask = isKick ? current.seqKick : current.seqSnare;
                const bool on = (isKick ? kickSteps : snareSteps)[(size_t) i].getToggleState();
                mask = (uint16_t) (on ? (mask | (1u << i)) : (mask & ~(1u << i)));
                commit();
            };
            canvas.addAndMakeVisible (b);
        }
    }
    kickRowLabel.setText ("Kick", juce::dontSendNotification);
    snareRowLabel.setText ("Snare", juce::dontSendNotification);
    canvas.addAndMakeVisible (kickRowLabel);
    canvas.addAndMakeVisible (snareRowLabel);
    seqFromPatternButton.onClick = [this]
    {
        unsigned short k = 0, s = 0;
        rd::patternToSequencer (current.style, current.drummer, current.pattern, k, s);
        current.seqKick = k;
        current.seqSnare = s;
        refreshSequencerButtons();
        commit();
    };
    seqClearButton.onClick = [this]
    {
        current.seqKick = 0;
        current.seqSnare = 0;
        refreshSequencerButtons();
        commit();
    };
    canvas.addAndMakeVisible (seqFromPatternButton);
    canvas.addAndMakeVisible (seqClearButton);

#if JUCE_IOS
    helpLabel.setText ("Load as a MIDI FX before your drum kit (Logic Pro / REM.DAW). Draw one long note per clip to choose the Part: "
                       "C-2 = Part 1 ... D#-1 = Part 16. Add a C0 note for a fill. Hold & drag \"Drag Part to MIDI\" onto a track, or tap to save.",
                       juce::dontSendNotification);
#else
    helpLabel.setText ("On this track, draw one long note per clip to choose the Part: C-2 = Part 1, C#-2 = Part 2 ... "
                       "D#-1 = Part 16. Add a C0 note where you want a fill (its velocity sets the intensity). "
                       "Route a second MIDI track (your drum kit) to receive MIDI from this one.",
                       juce::dontSendNotification);
#endif
    helpLabel.setColour (juce::Label::textColourId, RockDrummerLookAndFeel::textDim);
    helpLabel.setFont (juce::Font (juce::FontOptions (13.0f)));
    helpLabel.setJustificationType (juce::Justification::centredLeft);
    helpLabel.setMinimumHorizontalScale (1.0f);
    canvas.addAndMakeVisible (helpLabel);

    canvas.setBounds (0, 0, kDesignWidth, kDesignHeight);
    layoutCanvas();

    setResizable (true, false);
    setResizeLimits (540, 360, 2160, 1440);
    setSize (kDesignWidth, kDesignHeight);

#if JUCE_IOS
    midiDragOverlay = std::make_unique<IosMidiDragOverlay> (
        dragButton,
        [this] { return renderSelectedPartToTempMidi(); },
        [this] { exportSelectedPartMidi(); });
#endif

    selected = processor.getSelectedPart();
    lastGeneration = processor.getStateGeneration();
    auditionButton.setToggleState (processor.getAudition(), juce::dontSendNotification);
    selectPart (selected);
    updateKitButton();
    startTimerHz (15);
}

RockDrummerEditor::~RockDrummerEditor()
{
    stopTimer();
#if JUCE_IOS
    midiDragOverlay.reset();
    viewport.setViewedComponent (nullptr, false);
#endif
    setLookAndFeel (nullptr);
}

juce::File RockDrummerEditor::renderSelectedPartToTempMidi() const
{
    static std::atomic<uint32_t> exportSeq { 0 };

    auto name = juce::File::createLegalFileName (processor.getPartName (selected).trim());
    if (name.isEmpty())
        name = "Part " + juce::String (selected + 1);

    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getChildFile ("Rock Drummer")
                          .getChildFile ("Exports");
    root.createDirectory();

    // Prune stale temp export folders (> 60s old) so repeated drags never pile up or race in-flight drops
    const auto now = juce::Time::getCurrentTime();
    for (const auto& dir : root.findChildFiles (juce::File::findDirectories, false))
        if ((now - dir.getLastModificationTime()).inSeconds() > 60.0)
            dir.deleteRecursively();

    const auto batchDir = root.getChildFile (juce::String (++exportSeq));
    batchDir.createDirectory();
    auto file = batchDir.getChildFile (name + ".mid");
    processor.exportPartToMidi (selected, file);
    return file;
}

void RockDrummerEditor::exportSelectedPartMidi()
{
#if JUCE_IOS
    const auto file = renderSelectedPartToTempMidi();
    if (! file.existsAsFile())
        return;

    midiExportChooser = std::make_unique<juce::FileChooser> ("Export MIDI Part", file, "*.mid");
    midiExportChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                                    [] (const juce::FileChooser&) {});
#else
    auto name = juce::File::createLegalFileName (processor.getPartName (selected).trim());
    if (name.isEmpty())
        name = "Part " + juce::String (selected + 1);
    auto file = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                    .getChildFile ("Rock Drummer").getChildFile ("MIDI").getChildFile (name + ".mid")
                    .getNonexistentSibling();
    if (processor.exportPartToMidi (selected, file))
        file.revealToUser();
#endif
}

void RockDrummerEditor::setupKnob (Knob& k, const juce::String& name, std::function<void (float)> onChange)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setViewportIgnoreDragFlag (true);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 20);
    k.slider.setRange (0, 100, 1);
    k.slider.setTextValueSuffix ("%");
    k.slider.setDoubleClickReturnValue (true, 50);
    k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.slider.onValueChange = [&k, onChange] { onChange ((float) (k.slider.getValue() / 100.0)); };
    canvas.addAndMakeVisible (k.slider);

    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setColour (juce::Label::textColourId, RockDrummerLookAndFeel::textDim);
    canvas.addAndMakeVisible (k.label);
}

void RockDrummerEditor::setupCombo (juce::ComboBox& box, juce::Label& label, const juce::String& name, int count,
                                    const char* (*nameFn) (int), std::function<void (int)> onChange)
{
    for (int i = 0; i < count; ++i)
        box.addItem (nameFn (i), i + 1);
    box.onChange = [&box, onChange] { onChange (juce::jmax (0, box.getSelectedItemIndex())); };
    canvas.addAndMakeVisible (box);

    label.setText (name, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, RockDrummerLookAndFeel::textDim);
    canvas.addAndMakeVisible (label);
}

// ---------------------------------------------------------------------------

void RockDrummerEditor::selectPart (int index)
{
    selected = juce::jlimit (0, rd::kNumParts - 1, index);
    processor.setSelectedPart (selected);
    current = processor.getPart (selected);
    loadPartIntoControls();
    refreshPartButtons();
}

void RockDrummerEditor::loadPartIntoControls()
{
    const auto dn = juce::dontSendNotification;

    nameEditor.setText (processor.getPartName (selected), false);
    clipNoteLabel.setText ("Clip note for this Part: " + RockDrummerProcessor::noteName (rd::kFirstPartNote + selected), dn);

    styleBox.setSelectedItemIndex (juce::jlimit (0, styleBox.getNumItems() - 1, current.style), dn);
    rebuildStyleDependentMenus();

    complexityKnob.slider.setValue (current.complexity * 100.0, dn);
    humanizeKnob.slider.setValue (current.humanize * 100.0, dn);
    dynamicsKnob.slider.setValue (current.dynamics * 100.0, dn);
    timeBox.setSelectedItemIndex ((int) current.timeMode, dn);
    feelBox.setSelectedItemIndex ((int) current.feel, dn);
    backbeatBox.setSelectedItemIndex ((int) current.backbeat, dn);

    fillEveryBox.setSelectedItemIndex ((int) current.fillEvery, dn);
    fillStartBox.setSelectedItemIndex ((int) current.fillStart, dn);
    fillIntensityKnob.slider.setValue (current.fillIntensity * 100.0, dn);
    fillComplexityKnob.slider.setValue (current.fillComplexity * 100.0, dn);
    lengthSlider.setValue (current.lengthBars, dn);
    crashStartButton.setToggleState (current.crashOnStart, dn);
    crashAfterFillButton.setToggleState (current.crashAfterFill, dn);
    endingButton.setToggleState (current.endingHit, dn);
    for (int i = 0; i < 5; ++i)
        pieceButtons[(size_t) i].setToggleState ((current.pieces & (1u << i)) != 0, dn);

    seqEnableButton.setToggleState (current.seqEnabled, dn);
    refreshSequencerButtons();
}

void RockDrummerEditor::rebuildStyleDependentMenus()
{
    const auto& style = rd::getStyle (current.style);

    drummerBox.clear (juce::dontSendNotification);
    for (const auto& d : style.drummers)
        drummerBox.addItem (d.name, drummerBox.getNumItems() + 1);
    current.drummer = juce::jlimit (0, (int) style.drummers.size() - 1, current.drummer);
    drummerBox.setSelectedItemIndex (current.drummer, juce::dontSendNotification);
    drummerDescription.setText (rd::getDrummer (current.style, current.drummer).description, juce::dontSendNotification);

    const auto& drummer = rd::getDrummer (current.style, current.drummer);
    patternBox.clear (juce::dontSendNotification);
    for (int i = 0; i < (int) drummer.patterns.size(); ++i)
    {
        if (i == 0)
            patternBox.addSectionHeading (style.name + " patterns");
        if (i == style.sharedPatternCount)
            patternBox.addSectionHeading (drummer.name + "'s own patterns");
        patternBox.addItem (drummer.patterns[(size_t) i].name, i + 1);
    }
    current.pattern = juce::jlimit (0, (int) drummer.patterns.size() - 1, current.pattern);
    patternBox.setSelectedId (current.pattern + 1, juce::dontSendNotification);
    updateVariationLabel();
}

void RockDrummerEditor::refreshSequencerButtons()
{
    for (int i = 0; i < 16; ++i)
    {
        kickSteps[(size_t) i].setToggleState (((current.seqKick >> i) & 1) != 0, juce::dontSendNotification);
        snareSteps[(size_t) i].setToggleState (((current.seqSnare >> i) & 1) != 0, juce::dontSendNotification);
    }
}

void RockDrummerEditor::commit()
{
    processor.setPart (selected, current);
}

void RockDrummerEditor::refreshPartButtons()
{
    const int playingPart = processor.getPlayingPart();
    for (int i = 0; i < rd::kNumParts; ++i)
    {
        auto& b = partButtons[(size_t) i];
        juce::String label = juce::String (i + 1) + "   " + processor.getPartName (i);
        if (i == playingPart)
            label = juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6 ")) + label;
        b.setButtonText (label);

        juce::Colour c = RockDrummerLookAndFeel::panel;
        juce::Colour t = RockDrummerLookAndFeel::text;
        if (i == selected)
        {
            c = RockDrummerLookAndFeel::accent;
            t = juce::Colours::black;
        }
        else if (i == playingPart)
        {
            c = RockDrummerLookAndFeel::playing.withAlpha (0.35f);
        }
        b.setColour (juce::TextButton::buttonColourId, c);
        b.setColour (juce::TextButton::textColourOffId, t);
    }
}

void RockDrummerEditor::timerCallback()
{
    if (processor.getStateGeneration() != lastGeneration)
    {
        lastGeneration = processor.getStateGeneration();
        auditionButton.setToggleState (processor.getAudition(), juce::dontSendNotification);
        selected = processor.getSelectedPart();
        current = processor.getPart (selected);
        loadPartIntoControls();
        refreshPartButtons();
        updateKitButton();
    }

    const int playingPart = processor.getPlayingPart();
    const bool fill = processor.isClipFillHeld();
    if (playingPart != lastPlaying || fill != lastFillHeld)
    {
        lastPlaying = playingPart;
        lastFillHeld = fill;
        refreshPartButtons();

        juce::String status;
        if (playingPart >= 0)
            status = "Playing: " + juce::String (playingPart + 1) + " " + processor.getPartName (playingPart)
                   + (fill ? "  (fill)" : "");
        else
            status = "Waiting for a clip on this track";
        statusLabel.setText (status, juce::dontSendNotification);
        statusLabel.setColour (juce::Label::textColourId,
                               playingPart >= 0 ? RockDrummerLookAndFeel::playing : RockDrummerLookAndFeel::textDim);
    }

    syncIosDragOverlay (false);
}

void RockDrummerEditor::syncIosDragOverlay (bool force)
{
#if JUCE_IOS
    if (midiDragOverlay == nullptr)
        return;

    const bool modalOpen = juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0;
    const bool overlayAllowed = (kitPanel == nullptr) && ! modalOpen;
    if (force || ! midiDragOverlay->isAttached() || overlayAllowed != lastOverlayAllowed)
    {
        lastOverlayAllowed = overlayAllowed;
        midiDragOverlay->updateBoundsAndVisibility (overlayAllowed);
    }
#else
    (void) force;
#endif
}

void RockDrummerEditor::showKitMap()
{
    if (kitPanel != nullptr)
        return;
    juce::Component::SafePointer<RockDrummerEditor> safe (this);
    kitPanel = std::make_unique<KitMapPanel> (processor, [safe]
    {
        // Close after the click that triggered it has finished
        juce::MessageManager::callAsync ([safe]
        {
            if (safe != nullptr)
                safe->closeKitMap();
        });
    });
    addAndMakeVisible (*kitPanel);
    kitPanel->setBounds (getLocalBounds());
    kitPanel->toFront (true);
    syncIosDragOverlay (true);
}

void RockDrummerEditor::closeKitMap()
{
    kitPanel.reset();
    updateKitButton();
    syncIosDragOverlay (true);
}

void RockDrummerEditor::updateKitButton()
{
    const auto name = processor.getKitName();
    kitMapButton.setButtonText (name.isEmpty() ? juce::String ("Kit Map...") : "Kit: " + name);
}

// ---------------------------------------------------------------------------

void RockDrummerEditor::paint (juce::Graphics& g)
{
    g.fillAll (RockDrummerLookAndFeel::background);
}

void RockDrummerEditor::paintCanvas (juce::Graphics& g)
{
    g.fillAll (RockDrummerLookAndFeel::background);

    // Title
    g.setColour (RockDrummerLookAndFeel::accent);
    g.setFont (juce::Font (juce::FontOptions (24.0f, juce::Font::bold)));
    g.drawText ("ROCK DRUMMER", headerArea.withWidth (220), juce::Justification::centredLeft);

    auto drawPanel = [&g] (juce::Rectangle<int> r, const juce::String& title)
    {
        if (r.isEmpty())
            return;
        g.setColour (RockDrummerLookAndFeel::panel);
        g.fillRoundedRectangle (r.toFloat(), 8.0f);
        if (title.isNotEmpty())
        {
            g.setColour (RockDrummerLookAndFeel::text);
            g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
            g.drawText (title, r.reduced (12, 0).withHeight (30), juce::Justification::centredLeft);
        }
    };

    drawPanel (partsArea, "Parts");
    drawPanel (drummerArea, "Drummer");
    drawPanel (grooveArea, "Groove");
    drawPanel (fillsArea, "Fills");
    drawPanel (seqArea, "Kick & Snare Sequencer");
}

void RockDrummerEditor::updateVariationLabel()
{
    variationLabel.setText (current.seed <= 1 ? juce::String ("1 (as written)") : juce::String ((int) current.seed),
                            juce::dontSendNotification);
}

void RockDrummerEditor::resized()
{
    const int w = getWidth();
    const int h = getHeight();
    if (w > 0 && h > 0)
    {
        const float sx = (float) w / (float) kDesignWidth;
        const float sy = (float) h / (float) kDesignHeight;
        const float fitScale = juce::jmin (sx, sy);

#if JUCE_IOS
        viewport.setBounds (getLocalBounds());
        const float scale = juce::jmax (fitScale, kMinIosScale);
        const int scaledW = (int) std::ceil ((float) kDesignWidth * scale);
        const int scaledH = (int) std::ceil ((float) kDesignHeight * scale);
        const int contentW = juce::jmax (w, scaledW);
        const int contentH = juce::jmax (h, scaledH);
        viewportContent.setSize (contentW, contentH);
        const float dx = (float) (contentW - scaledW) * 0.5f;
        const float dy = (float) (contentH - scaledH) * 0.5f;
        canvas.setTransform (juce::AffineTransform::scale (scale).translated (dx, dy));
#else
        const float dx = ((float) w - (float) kDesignWidth * fitScale) * 0.5f;
        const float dy = ((float) h - (float) kDesignHeight * fitScale) * 0.5f;
        canvas.setTransform (juce::AffineTransform::scale (fitScale).translated (dx, dy));
#endif
    }

    if (kitPanel != nullptr)
        kitPanel->setBounds (getLocalBounds());

    syncIosDragOverlay (true);
}

void RockDrummerEditor::parentHierarchyChanged()
{
    syncIosDragOverlay (true);
}

void RockDrummerEditor::layoutCanvas()
{
    auto r = canvas.getLocalBounds().reduced (12);

    // Header
    headerArea = r.removeFromTop (40);
    {
        auto h = headerArea;
        h.removeFromLeft (230);
        kitMapButton.setBounds (h.removeFromRight (190).reduced (0, 6));
        h.removeFromRight (10);
        auditionButton.setBounds (h.removeFromLeft (330));
        statusLabel.setBounds (h);
    }
    r.removeFromTop (8);

    // Help text at the bottom
    helpLabel.setBounds (r.removeFromBottom (44));
    r.removeFromBottom (6);

    // Parts column
    partsArea = r.removeFromLeft (220);
    {
        auto p = partsArea.reduced (10);
        p.removeFromTop (28);
        auto bottom = p.removeFromBottom (126);
        const int rowH = juce::jmin (28, p.getHeight() / rd::kNumParts);
        for (auto& b : partButtons)
            b.setBounds (p.removeFromTop (rowH).reduced (0, 1));

        bottom.removeFromTop (6);
        nameEditor.setBounds (bottom.removeFromTop (26));
        bottom.removeFromTop (4);
        clipNoteLabel.setBounds (bottom.removeFromTop (22));
        bottom.removeFromTop (4);
        auto buttons = bottom.removeFromTop (26);
        copyButton.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2).reduced (2, 0));
        pasteButton.setBounds (buttons.reduced (2, 0));
        bottom.removeFromTop (6);
        dragButton.setBounds (bottom.removeFromTop (28).reduced (2, 0));
    }
    r.removeFromLeft (10);

    // Main area: two rows of panels and the sequencer
    auto top = r.removeFromTop (220);
    drummerArea = top.removeFromLeft (top.getWidth() / 2 - 5);
    top.removeFromLeft (10);
    grooveArea = top;
    r.removeFromTop (10);
    fillsArea = r.removeFromTop (190);
    r.removeFromTop (10);
    seqArea = r;

    // Drummer panel
    {
        auto d = drummerArea.reduced (12);
        d.removeFromTop (30);
        auto row = [&d] (juce::Label& l, juce::ComboBox& c)
        {
            auto line = d.removeFromTop (30);
            l.setBounds (line.removeFromLeft (70));
            c.setBounds (line.reduced (0, 2));
            d.removeFromTop (4);
        };
        row (styleLabel, styleBox);
        row (drummerLabel, drummerBox);
        drummerDescription.setBounds (d.removeFromTop (34).withTrimmedLeft (70));
        row (patternLabel, patternBox);
        auto varRow = d.removeFromTop (28);
        variationTitle.setBounds (varRow.removeFromLeft (70));
        prevVariationButton.setBounds (varRow.removeFromLeft (34));
        variationLabel.setBounds (varRow.removeFromLeft (160));
        nextVariationButton.setBounds (varRow.removeFromLeft (34));
    }

    // Groove panel
    {
        auto g = grooveArea.reduced (12);
        g.removeFromTop (30);
        auto knobs = g.removeFromLeft (3 * 88);
        auto piecesRow = knobs.removeFromBottom (26);
        piecesLabel.setBounds (knobs.removeFromBottom (20));
        for (auto* k : { &complexityKnob, &humanizeKnob, &dynamicsKnob })
        {
            auto col = knobs.removeFromLeft (88);
            k->label.setBounds (col.removeFromTop (20));
            k->slider.setBounds (col.removeFromTop (96));
        }
        static const int widths[5] = { 46, 52, 48, 70, 48 }; // Kick, Snare, Hats, Cymbals, Toms
        for (int i = 0; i < 5; ++i)
            pieceButtons[(size_t) i].setBounds (piecesRow.removeFromLeft (widths[i]).reduced (1, 0));
        g.removeFromLeft (10);
        for (auto pair : { std::make_pair (&timeLabel, &timeBox), std::make_pair (&feelLabel, &feelBox),
                           std::make_pair (&backbeatLabel, &backbeatBox) })
        {
            pair.first->setBounds (g.removeFromTop (20));
            pair.second->setBounds (g.removeFromTop (28));
            g.removeFromTop (8);
        }
    }

    // Fills panel
    {
        auto f = fillsArea.reduced (12);
        f.removeFromTop (30);
        auto combos = f.removeFromLeft (220);
        fillEveryLabel.setBounds (combos.removeFromTop (20));
        fillEveryBox.setBounds (combos.removeFromTop (28));
        combos.removeFromTop (10);
        fillStartLabel.setBounds (combos.removeFromTop (20));
        fillStartBox.setBounds (combos.removeFromTop (28));

        f.removeFromLeft (16);
        for (auto* k : { &fillIntensityKnob, &fillComplexityKnob })
        {
            auto col = f.removeFromLeft (90);
            k->label.setBounds (col.removeFromTop (20));
            k->slider.setBounds (col.removeFromTop (100));
        }

        f.removeFromLeft (16);
        lengthLabel.setBounds (f.removeFromTop (20));
        lengthSlider.setBounds (f.removeFromTop (28).withWidth (170));
        f.removeFromTop (10);
        crashStartButton.setBounds (f.removeFromTop (26).withWidth (220));
        crashAfterFillButton.setBounds (f.removeFromTop (26).withWidth (220));
        endingButton.setBounds (f.removeFromTop (26).withWidth (300));
    }

    // Sequencer panel
    {
        auto s = seqArea.reduced (12);
        auto titleRow = s.removeFromTop (30);
        titleRow.removeFromLeft (200);
        seqEnableButton.setBounds (titleRow.removeFromLeft (200));
        seqClearButton.setBounds (titleRow.removeFromRight (80).reduced (0, 2));
        titleRow.removeFromRight (8);
        seqFromPatternButton.setBounds (titleRow.removeFromRight (150).reduced (0, 2));

        s.removeFromTop (6);
        auto layoutRow = [] (juce::Rectangle<int> row, juce::Label& label, std::array<juce::TextButton, 16>& steps)
        {
            label.setBounds (row.removeFromLeft (60));
            const int w = row.getWidth() / 16;
            for (int i = 0; i < 16; ++i)
            {
                auto cell = row.removeFromLeft (w);
                if (i % 4 == 0 && i > 0)
                    cell.removeFromLeft (3);
                steps[(size_t) i].setBounds (cell.reduced (2));
            }
        };
        const int rowH = juce::jmin (40, s.getHeight() / 2);
        layoutRow (s.removeFromTop (rowH), kickRowLabel, kickSteps);
        layoutRow (s.removeFromTop (rowH), snareRowLabel, snareSteps);
    }
}

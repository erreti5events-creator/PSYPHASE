#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace ui
{
struct Look : juce::LookAndFeel_V4
{
    Look();
    juce::Typeface::Ptr med, semi;
    juce::Font font (float size, bool bold = false) const;
};

// Comando generico: legge e scrive attraverso funzioni, cosi' lo slave puo' pilotare il master
struct Bind
{
    ParamDef def; std::function<float()> get; std::function<void (float, int)> set;
};

class Knob : public juce::Component, public juce::SettableTooltipClient
{
public:
    Knob (Look&, Bind, juce::String label, juce::Colour, std::function<juce::String (float)> fmt, bool dial = false);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void refresh();
    juce::String label;
private:
    void openEditor();
    float norm (float v) const; float denorm (float n) const;
    Look& lf; Bind b; juce::Colour col; std::function<juce::String (float)> fmt; bool dial;
    float shown = 0, dragN = 0; bool dragging = false; std::unique_ptr<juce::TextEditor> ed; juce::NormalisableRange<float> range;
};

class Toggle : public juce::Component, public juce::SettableTooltipClient
{
public:
    Toggle (Look&, juce::String text, juce::Colour onCol, std::function<bool()> get, std::function<void()> click);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void refresh();
    juce::String text; bool enabled = true;
private:
    Look& lf; juce::Colour col; std::function<bool()> get; std::function<void()> click; bool on = false;
};

class Segments : public juce::Component, public juce::SettableTooltipClient
{
public:
    Segments (Look&, juce::StringArray, std::vector<juce::Colour>, std::function<int()> get, std::function<void (int)> set);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void refresh();
private:
    Look& lf; juce::StringArray items; std::vector<juce::Colour> cols; std::function<int()> get; std::function<void (int)> set; int cur = -1;
};

class Steps : public juce::Component, public juce::SettableTooltipClient
{
public:
    Steps (Look&, PsyPhaseProcessor&, int lane, juce::Colour);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void refresh();
private:
    Look& lf; PsyPhaseProcessor& p; int lane; juce::Colour col; std::array<float, 4> v {}; int drag = -1; float start = 0;
};

// Lettura dal vivo dell'ultimo quarto completo, uguale per oscilloscopio e misure
struct Live
{
    std::array<std::vector<double>, psy::NLANES> low; std::array<std::vector<float>, psy::NLANES> full;
    std::array<bool, psy::NLANES> on {}; double rate = 6000, spbLow = 1500, startLow = 0, startFull = 0, spb = 12000; bool valid = false;
    psy::Metrics m; float fit = 0;
    bool update (PsyPhaseProcessor&, bool wantFull);
private:
    int64_t lastHead = 0; double lastBeat = 0;
};

class Scope : public juce::Component, public juce::SettableTooltipClient
{
public:
    Scope (Look&, PsyPhaseProcessor&, Live&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void resized() override;
    bool full = false;
private:
    float handleX (int lane) const; int hit (juce::Point<float>) const;
    juce::Rectangle<float> plot() const;
    Look& lf; PsyPhaseProcessor& p; Live& live; Toggle view; int drag = -1;
};

class LanePanel : public juce::Component
{
public:
    LanePanel (Look&, PsyPhaseProcessor&, int lane);
    void paint (juce::Graphics&) override; void resized() override; void refresh();
private:
    Look& lf; PsyPhaseProcessor& p; int lane; juce::Colour col; std::vector<std::unique_ptr<Knob>> knobs; Toggle mute, solo, pol; Steps steps; juce::String info;
};

class GroupPanel : public juce::Component
{
public:
    GroupPanel (Look&, PsyPhaseProcessor&);
    void paint (juce::Graphics&) override; void resized() override; void refresh();
private:
    Look& lf; PsyPhaseProcessor& p; std::vector<std::unique_ptr<Knob>> knobs; Segments trig; Toggle dPhase, dLevel, dTail; juce::String status; float gr = 0, out = 0;
};

class FitPanel : public juce::Component
{
public:
    FitPanel (Look&, PsyPhaseProcessor&, Live&);
    void paint (juce::Graphics&) override;
private:
    Look& lf; PsyPhaseProcessor& p; Live& live;
};

class AutoButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    AutoButton (Look&, PsyPhaseProcessor&);
    void paint (juce::Graphics&) override; void mouseUp (const juce::MouseEvent&) override;
private:
    Look& lf; PsyPhaseProcessor& p;
};

class MessageBar : public juce::Component
{
public:
    MessageBar (Look&, PsyPhaseProcessor&);
    void paint (juce::Graphics&) override; void mouseUp (const juce::MouseEvent&) override; void refresh();
private:
    Look& lf; PsyPhaseProcessor& p; juce::StringArray msgs; int idx = 0, serial = -1;
};
} // namespace ui

class PsyPhaseEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PsyPhaseEditor (PsyPhaseProcessor&);
    ~PsyPhaseEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void refreshNow() { timerCallback(); }
private:
    struct Content : juce::Component { PsyPhaseEditor& e; explicit Content (PsyPhaseEditor& x) : e (x) {} void paint (juce::Graphics& g) override { e.paintContent (g); } };
    void paintContent (juce::Graphics&);
    void timerCallback() override;
    void layoutFor (int role);
    PsyPhaseProcessor& p; ui::Look lf; ui::Live live; Content content; juce::TooltipWindow tips { this, 600 };
    ui::Segments role, link, compare; ui::Toggle undo; ui::AutoButton autoB; ui::Scope scope; ui::FitPanel fit; ui::MessageBar bar;
    std::array<std::unique_ptr<ui::LanePanel>, psy::NLANES> lanes; ui::GroupPanel group;
    int shownRole = -1, baseW = 1120, baseH = 716, frame = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PsyPhaseEditor)
};

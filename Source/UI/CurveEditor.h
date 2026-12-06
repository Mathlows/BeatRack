#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"

namespace br
{
class CurveEditor : public juce::Component, private juce::Timer
{
public:
    enum class Tool { Points, Step, RampUp, RampDown, Triangle };

    explicit CurveEditor (BeatRackProcessor& p);
    ~CurveEditor() override;

    void setTarget (int slot, int lane);
    int getSlot() const { return effect; }
    int getLane() const { return lane; }
    int getPattern() const;

    void setTool (Tool t) { tool = t; }
    Tool getTool() const { return tool; }
    void setGrid (int divisions) { grid = juce::jlimit (1, 64, divisions); repaint(); }
    int getGrid() const { return grid; }
    void setGridY (int divisions) { gridY = juce::jlimit (1, 64, divisions); repaint(); }
    int getGridY() const { return gridY; }
    void setShowScope (bool s) { showScope = s; repaint(); }
    bool getShowScope() const { return showScope; }
    void setSnap (bool s) { snap = s; }
    bool getSnap() const { return snap; }

    Curve current() const;
    void apply (const Curve& c, bool withUndo = true);  // remplace la courbe affichée
    void undo();
    bool canUndo() const { return ! undoStack.empty(); }

    std::function<void()> onEdited;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    BeatRackProcessor& proc;
    int effect = 0, lane = 0;   // effect = slot affiché
    int type() const { return juce::jmax (0, proc.getSlotType (effect)); }
    int gridY = 8;
    bool showScope = true;
    void paintScope (juce::Graphics&, juce::Rectangle<float> a, juce::Colour colour) const;
    Tool tool = Tool::Points;
    int grid = 16;
    bool snap = true;

    Curve editing;              // copie locale pendant un geste
    int dragPoint = -1, dragBend = -1, hoverPoint = -1, hoverBend = -1;
    float bendStart = 0.0f;
    int lastPaintCell = -1;
    float lastPaintY = -1.0f;
    int lastVersion = -1, lastPattern = -1;

    struct UndoEntry { int e, lane, p; Curve c; };
    std::vector<UndoEntry> undoStack;

    juce::Rectangle<float> plotArea() const;
    juce::Point<float> toScreen (float x, float y) const;
    juce::Point<float> fromScreen (juce::Point<float> p) const;   // non borné
    float snapX (float x) const;
    float snapY (float y) const;
    int hitPoint (juce::Point<float> pos) const;
    int hitBend (juce::Point<float> pos) const;
    juce::Point<float> bendHandle (int seg) const;
    void pushUndo();
    void commit();
    void paintAt (juce::Point<float> pos);
    juce::String topLabel() const;
    juce::String bottomLabel() const;

    void timerCallback() override;
};
} // namespace br

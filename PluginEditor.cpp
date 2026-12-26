#include "PluginEditor.h"
#include <BinaryData.h>

using namespace psy;

namespace ui
{
static const juce::Colour cBg (0xff17121f), cPanel (0xff221b2e), cWell (0xff120e19), cLine (0xff3b314f), cText (0xfff1ebf8), cMute (0xffa79cbd), cBad (0xffff4470), cSum (0xffffe8b3), cInk (0xff17121f);
static const juce::Colour cLane[NLANES] = { juce::Colour (0xffff8148), juce::Colour (0xff2fd4bd), juce::Colour (0xffc2a2ff) };
static const char* const laneTitle[NLANES] = { "KICK", "BASS", "SUB" };

static juce::String num (float v, int dec, bool sign = false) { if (std::abs (v) < 0.5f * std::pow (10.0f, (float) -dec)) v = 0; return (sign && v > 0 ? "+" : "") + juce::String (v, dec); }
static void panel (juce::Graphics& g, juce::Rectangle<float> r) { g.setColour (cPanel); g.fillRoundedRectangle (r, 6.0f); }

//============================================================================== aspetto
Look::Look()
{
    med  = juce::Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchMedium_ttf, BinaryData::ChakraPetchMedium_ttfSize);
    semi = juce::Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchSemiBold_ttf, BinaryData::ChakraPetchSemiBold_ttfSize);
    setDefaultSansSerifTypeface (med);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xfff1ebf8)); setColour (juce::TooltipWindow::textColourId, cInk); setColour (juce::TooltipWindow::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::backgroundColourId, cWell); setColour (juce::TextEditor::textColourId, cText); setColour (juce::TextEditor::outlineColourId, cLine); setColour (juce::TextEditor::focusedOutlineColourId, cText);
    setColour (juce::CaretComponent::caretColourId, cText); setColour (juce::TextEditor::highlightColourId, cLine);
}
juce::Font Look::font (float size, bool bold) const { return juce::Font (juce::FontOptions (bold ? semi : med).withHeight (size)); }

//============================================================================== manopola
Knob::Knob (Look& l, Bind bi, juce::String lab, juce::Colour c, std::function<juce::String (float)> f, bool d)
    : label (std::move (lab)), lf (l), b (std::move (bi)), col (c), fmt (std::move (f)), dial (d), range (b.def.lo, b.def.hi, b.def.step)
{
    if (b.def.skewMid > 0) range.setSkewForCentre (b.def.skewMid);
    shown = b.get(); setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}
float Knob::norm (float v) const   { return range.convertTo0to1 (juce::jlimit (b.def.lo, b.def.hi, v)); }
float Knob::denorm (float n) const { return range.snapToLegalValue (range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, n))); }
void Knob::refresh() { const float v = b.get(); if (std::abs (v - shown) > 1.0e-5f) { shown = v; repaint(); } }

void Knob::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(); const float n = norm (shown), pi = juce::MathConstants<float>::pi;
    if (dial)
    {
        // quadrante di fase: giro completo, 0 in alto
        const float d = std::min (r.getWidth(), r.getHeight()) - 4; const auto c = r.withSizeKeepingCentre (d, d); const auto o = c.getCentre(); const float R = d * 0.5f;
        g.setColour (cWell); g.fillEllipse (c); g.setColour (cLine); g.drawEllipse (c.reduced (0.75f), 1.5f);
        for (int i = 0; i < 24; ++i) { const float a = (float) i * pi / 12.0f, r0 = R - (i % 6 == 0 ? 10.0f : 6.0f); g.setColour (i % 6 == 0 ? cMute : cLine); g.drawLine (o.x + std::sin (a) * r0, o.y - std::cos (a) * r0, o.x + std::sin (a) * (R - 3), o.y - std::cos (a) * (R - 3), i % 6 == 0 ? 1.6f : 1.0f); }
        const float a = shown * pi / 180.0f; juce::Path arc; arc.addCentredArc (o.x, o.y, R - 13, R - 13, 0, 0, a, true); g.setColour (col.withAlpha (0.45f)); g.strokePath (arc, juce::PathStrokeType (3.0f));
        g.setColour (col); g.drawLine (o.x + std::sin (a) * (R - 26), o.y - std::cos (a) * (R - 26), o.x + std::sin (a) * (R - 3), o.y - std::cos (a) * (R - 3), 3.0f);
        g.setColour (cText); g.setFont (lf.font (20, true)); g.drawText (fmt (shown), c.toNearestInt().translated (0, -5), juce::Justification::centred);
        g.setColour (cMute); g.setFont (lf.font (12)); g.drawText (label, c.toNearestInt().translated (0, 12), juce::Justification::centred);
        return;
    }
    auto a = r; g.setColour (cMute); g.setFont (lf.font (12)); g.drawText (label, a.removeFromTop (14), juce::Justification::centred, false);
    auto t = a.removeFromBottom (15); const float d = std::min (a.getWidth(), a.getHeight()) - 2; const auto o = a.getCentre().translated (0, d * 0.05f); const float R = d * 0.5f;
    const float s = -0.78f * pi, e = 0.78f * pi, x = s + n * (e - s); const float z = b.def.lo < 0 && b.def.hi > 0 ? s + norm (0) * (e - s) : (b.def.def >= b.def.hi ? e : s);
    juce::Path bg, fg; bg.addCentredArc (o.x, o.y, R - 2, R - 2, 0, s, e, true); g.setColour (cLine); g.strokePath (bg, juce::PathStrokeType (3.0f));
    if (std::abs (x - z) > 0.01f) { fg.addCentredArc (o.x, o.y, R - 2, R - 2, 0, std::min (x, z), std::max (x, z), true); g.setColour (col); g.strokePath (fg, juce::PathStrokeType (3.0f)); }
    g.setColour (cText); g.drawLine (o.x, o.y, o.x + std::sin (x) * (R - 5), o.y - std::cos (x) * (R - 5), 2.2f);
    g.setFont (lf.font (13)); g.drawText (fmt (shown), t.expanded (8, 0), juce::Justification::centred, false);
}
void Knob::mouseDown (const juce::MouseEvent& e) { if (e.mods.isPopupMenu()) { openEditor(); return; } dragging = true; dragN = dial ? shown : norm (shown); b.set (0, 1); }
void Knob::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const float k = e.mods.isShiftDown() ? 0.1f : 1.0f, d = (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY());
    if (dial) { float v = std::fmod (dragN + d * k + 3600.0f, 360.0f); b.set (range.snapToLegalValue (v), 0); }
    else b.set (denorm (dragN + d * k / 180.0f), 0);
    refresh();
}
void Knob::mouseUp (const juce::MouseEvent&) { if (dragging) { dragging = false; b.set (0, 2); } }
void Knob::mouseDoubleClick (const juce::MouseEvent&) { b.set (0, 1); b.set (b.def.def, 0); b.set (0, 2); refresh(); }
void Knob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const float k = (e.mods.isShiftDown() ? 0.1f : 1.0f) * w.deltaY; b.set (0, 1);
    if (dial) b.set (range.snapToLegalValue (std::fmod (shown + k * 40.0f + 720.0f, 360.0f)), 0); else b.set (denorm (norm (shown) + k * 0.15f), 0);
    b.set (0, 2); refresh();
}
void Knob::openEditor()
{
    ed = std::make_unique<juce::TextEditor>(); addAndMakeVisible (*ed); ed->setFont (lf.font (14)); ed->setJustification (juce::Justification::centred);
    ed->setBounds (getLocalBounds().withSizeKeepingCentre (std::min (64, getWidth()), 22)); ed->setText (juce::String (shown, 2), false); ed->selectAll(); ed->grabKeyboardFocus();
    auto done = [this] (bool ok) { if (ed == nullptr) return; const float v = ed->getText().replaceCharacter (',', '.').getFloatValue(); if (ok) { b.set (0, 1); b.set (range.snapToLegalValue (juce::jlimit (b.def.lo, b.def.hi, v)), 0); b.set (0, 2); } juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<Knob> (this)] { if (sp != nullptr) { sp->ed.reset(); sp->refresh(); } }); };
    ed->onReturnKey = [done] { done (true); }; ed->onEscapeKey = [done] { done (false); }; ed->onFocusLost = [done] { done (true); };
}

//============================================================================== pulsanti
Toggle::Toggle (Look& l, juce::String t, juce::Colour c, std::function<bool()> g, std::function<void()> k) : text (std::move (t)), lf (l), col (c), get (std::move (g)), click (std::move (k)) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
void Toggle::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f); on = get();
    g.setColour (on ? col : cWell); g.fillRoundedRectangle (r, 4); if (! on) { g.setColour (cLine); g.drawRoundedRectangle (r, 4, 1); }
    g.setColour (on ? cInk : (enabled ? cText : cLine.brighter (0.2f))); g.setFont (lf.font (13, true)); g.drawText (text, getLocalBounds(), juce::Justification::centred, false);
}
void Toggle::mouseUp (const juce::MouseEvent& e) { if (enabled && contains (e.getPosition())) { click(); repaint(); } }
void Toggle::refresh() { if (get() != on) repaint(); }

Segments::Segments (Look& l, juce::StringArray i, std::vector<juce::Colour> c, std::function<int()> g, std::function<void (int)> s) : lf (l), items (std::move (i)), cols (std::move (c)), get (std::move (g)), set (std::move (s)) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
void Segments::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f); g.setColour (cWell); g.fillRoundedRectangle (r, 4); g.setColour (cLine); g.drawRoundedRectangle (r, 4, 1); cur = get();
    const float w = r.getWidth() / (float) items.size();
    for (int i = 0; i < items.size(); ++i)
    {
        const auto c = juce::Rectangle<float> (r.getX() + (float) i * w, r.getY(), w, r.getHeight());
        if (i == cur) { g.setColour (cols[(size_t) i % cols.size()]); g.fillRoundedRectangle (c.reduced (2), 3); }
        g.setColour (i == cur ? cInk : cMute); g.setFont (lf.font (13, true)); g.drawText (items[i], c, juce::Justification::centred, false);
    }
}
void Segments::mouseUp (const juce::MouseEvent& e) { if (contains (e.getPosition())) { set (juce::jlimit (0, items.size() - 1, e.x * items.size() / std::max (1, getWidth()))); repaint(); } }
void Segments::refresh() { if (get() != cur) repaint(); }

//============================================================================== quattro passi
Steps::Steps (Look& l, PsyPhaseProcessor& pr, int la, juce::Colour c) : lf (l), p (pr), lane (la), col (c) { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
void Steps::refresh() { bool ch = false; for (int i = 0; i < 4; ++i) { const float x = p.laneValue (lane, pSt1 + i); ch = ch || x != v[(size_t) i]; v[(size_t) i] = x; } if (ch) repaint(); }
void Steps::paint (juce::Graphics& g)
{
    const float w = (float) getWidth() / 4.0f; g.setColour (cMute); g.setFont (lf.font (12)); g.drawText ("VOLUME DEI 4 PASSI", 2, 0, getWidth(), 14, juce::Justification::left);
    const float y0 = 17, h = (float) getHeight() - y0, bh = h - 15;
    for (int i = 0; i < 4; ++i)
    {
        const auto r = juce::Rectangle<float> ((float) i * w, y0, w, h).reduced (2, 0); g.setColour (cWell); g.fillRoundedRectangle (r, 3);
        const float mid = y0 + bh * 0.5f, y = v[(size_t) i] / 9.0f * (bh * 0.5f - 1); g.setColour (cLine); g.fillRect (r.getX() + 4, mid - 0.5f, r.getWidth() - 8, 1.0f);
        g.setColour (col); if (std::abs (y) > 0.3f) g.fillRect (r.getX() + 4, y > 0 ? mid - y : mid, r.getWidth() - 8, std::abs (y));
        g.setColour (std::abs (v[(size_t) i]) < 0.05f ? cMute : cText); g.setFont (lf.font (12)); g.drawText (num (v[(size_t) i], 1, true), r.withTop (r.getBottom() - 16), juce::Justification::centred, false);
    }
}
void Steps::mouseDown (const juce::MouseEvent& e) { drag = juce::jlimit (0, 3, e.x * 4 / std::max (1, getWidth())); start = p.laneValue (lane, pSt1 + drag); p.setLaneParamFromUi (lane, pSt1 + drag, 0, 1); }
void Steps::mouseDrag (const juce::MouseEvent& e) { if (drag >= 0) { p.setLaneParamFromUi (lane, pSt1 + drag, juce::jlimit (-9.0f, 9.0f, start - (float) e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.02f : 0.12f)), 0); refresh(); } }
void Steps::mouseUp (const juce::MouseEvent&) { if (drag >= 0) p.setLaneParamFromUi (lane, pSt1 + drag, 0, 2); drag = -1; }
void Steps::mouseDoubleClick (const juce::MouseEvent& e) { const int i = juce::jlimit (0, 3, e.x * 4 / std::max (1, getWidth())); p.setLaneParamFromUi (lane, pSt1 + i, 0, 1); p.setLaneParamFromUi (lane, pSt1 + i, 0, 0); p.setLaneParamFromUi (lane, pSt1 + i, 0, 2); refresh(); }

//============================================================================== lettura dal vivo
bool Live::update (PsyPhaseProcessor& p, bool wantFull)
{
    auto& L = p.shared(); const bool split = ! p.hasSlaves(); int64_t head = INT64_MAX; std::array<double, NLANES> sh {};
    for (int i = 0; i < NLANES; ++i)
    {
        on[(size_t) i] = split ? i != SUB : L.lane[(size_t) i].count > 0;
        sh[(size_t) i] = L.pdc[KICK] - L.pdc[(size_t) i];
        if (on[(size_t) i]) { const auto h = L.lane[(size_t) i].post.headPos.load(); if (h < INT64_MIN / 4) { on[(size_t) i] = false; continue; } head = std::min (head, h - (int64_t) std::ceil (sh[(size_t) i])); }
    }
    const double bpm = p.curBpm; if (head == INT64_MAX || bpm < 10) return false;
    spb = p.sr * 60.0 / bpm; const double org = p.ppqOrigin, phi = L.phi + L.gridMs * 0.001 * p.sr, pad = 0.04 * p.sr;
    const double b = std::floor (((double) head - pad - phi) / spb + org) - 1.0;           // ultimo quarto completo
    if (head == lastHead && b == lastBeat) return false;
    if (b == lastBeat && valid && ((double) std::abs (head - lastHead) < 0.06 * p.sr)) return false;
    lastHead = head; lastBeat = b;
    const int D = lowDecim (p.sr); const double t0 = (b - 1.0 - org) * spb + phi - pad; const auto a = (int64_t) std::floor (t0); const int n = (int) (2.0 * spb + 2.0 * pad);
    rate = p.sr / D; spbLow = spb / D; startLow = (pad + spb) / D; startFull = pad + spb;
    std::vector<float> x ((size_t) n);
    for (int i = 0; i < NLANES; ++i)
    {
        if (! on[(size_t) i]) { low[(size_t) i].clear(); full[(size_t) i].clear(); continue; }
        L.lane[(size_t) i].post.read (a + (int64_t) std::llround (sh[(size_t) i]), n, x.data()); const float g = split ? 1.0f : p.fader[(size_t) i]; for (auto& s : x) s *= g;
        low[(size_t) i] = lowBand (x, p.sr); if (wantFull) full[(size_t) i] = x; else full[(size_t) i].clear();
    }
    std::array<const std::vector<double>*, NLANES> q {}; for (int i = 0; i < NLANES; ++i) if (on[(size_t) i]) q[(size_t) i] = &low[(size_t) i];
    const double f0 = p.haveResult && p.lastResult.freq[SUB] > 30 && p.lastResult.freq[SUB] < 90 ? p.lastResult.freq[SUB] : (p.haveResult && p.lastResult.freq[BASS] > 30 && p.lastResult.freq[BASS] < 90 ? p.lastResult.freq[BASS] : 50.0);
    m = measureLow (q, rate, spbLow, { pad / D, startLow }, p.isMaster() ? p.groupValue (gTarget) : -2.0, f0);
    const float f = (float) m.fit(); fit = ! valid || std::abs (f - fit) > 25 ? f : fit + (f - fit) * 0.35f; valid = m.valid;
    return true;
}

//============================================================================== oscilloscopio
Scope::Scope (Look& l, PsyPhaseProcessor& pr, Live& li) : lf (l), p (pr), live (li), view (l, "SOLO BASSE", cText, [this] { return ! full; }, [this] { full = ! full; repaint(); })
{
    addAndMakeVisible (view); view.setTooltip ("Mostra solo la banda 25-180 Hz oppure tutto il segnale");
    setTooltip ("L'ultimo quarto suonato, dopo le correzioni. Trascina le linee CODA e DUCK per spostarle.");
}
void Scope::resized() { view.setBounds (getWidth() - 104, 7, 96, 20); }
juce::Rectangle<float> Scope::plot() const { return getLocalBounds().toFloat().withTrimmedTop (34).withTrimmedBottom (10).reduced (12, 0); }
float Scope::handleX (int l) const
{
    if (p.laneValue (l, pDepth) < 1 || ! live.on[(size_t) l]) return -100;
    const auto r = plot(); return r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, p.laneValue (l, pLen) * 0.01f * 0.25f);
}
int Scope::hit (juce::Point<float> q) const { int best = -1; float bd = 9; for (int l : { (int) KICK, (int) BASS, (int) SUB }) { const float d = std::abs (q.x - handleX (l)); if (d < bd) { bd = d; best = l; } } return best; }
void Scope::mouseMove (const juce::MouseEvent& e) { setMouseCursor (hit (e.position) >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor); }
void Scope::mouseDown (const juce::MouseEvent& e) { drag = hit (e.position); if (drag >= 0) p.setLaneParamFromUi (drag, pLen, 0, 1); }
void Scope::mouseDrag (const juce::MouseEvent& e)
{
    if (drag < 0) return; const auto r = plot(); const float v = juce::jlimit (20.0f, 400.0f, (e.position.x - r.getX()) / r.getWidth() * 400.0f); p.setLaneParamFromUi (drag, pLen, v, 0); repaint();
}
void Scope::mouseUp (const juce::MouseEvent&) { if (drag >= 0) p.setLaneParamFromUi (drag, pLen, 0, 2); drag = -1; }

void Scope::paint (juce::Graphics& g)
{
    const auto all = getLocalBounds().toFloat(); panel (g, all);
    const auto r = plot(); const float mapH = 12, gap = 8, sumH = (r.getHeight() - mapH - gap * 2) * 0.42f;
    const auto top = r.withHeight (r.getHeight() - mapH - gap * 2 - sumH), map = juce::Rectangle<float> (r.getX(), top.getBottom() + gap, r.getWidth(), mapH), bot = juce::Rectangle<float> (r.getX(), map.getBottom() + gap, r.getWidth(), sumH);
    const double bpm = p.curBpm;
    // legenda
    float lx = 14; g.setFont (lf.font (13, true));
    for (int i = 0; i < NLANES; ++i) if (live.on[(size_t) i]) { g.setColour (cLane[i]); g.fillRoundedRectangle (lx, 13, 12, 7, 2); g.setColour (cText); g.drawText (laneTitle[i], (int) lx + 17, 8, 44, 18, juce::Justification::left); lx += 62; }
    if (bpm > 10 && getWidth() > 500) { g.setColour (cMute); g.setFont (lf.font (13)); g.drawText ((bpm == std::floor (bpm) ? juce::String ((int) bpm) : juce::String (bpm, 1)) + " BPM, un passo = " + juce::String (15000.0 / bpm, 1) + " ms", (int) lx + 8, 8, 260, 18, juce::Justification::left); }
    for (auto& a : { top, bot }) { g.setColour (cWell); g.fillRect (a); }
    for (int s = 0; s < 4; ++s) { const float x = r.getX() + r.getWidth() * (float) s * 0.25f; g.setColour (cLine); if (s > 0) { g.fillRect (x, top.getY(), 1.0f, top.getHeight()); g.fillRect (x, bot.getY(), 1.0f, bot.getHeight()); } }
    g.setColour (cLine.withAlpha (0.6f)); g.fillRect (r.getX(), top.getCentreY(), r.getWidth(), 1.0f); g.fillRect (r.getX(), bot.getCentreY(), r.getWidth(), 1.0f);

    if (! live.valid)
    {
        g.setColour (cWell); g.fillRect (map); g.setColour (cMute); g.setFont (lf.font (15)); g.drawText (p.playing ? "In attesa di segnale" : "Premi Play in Cubase", top, juce::Justification::centred); return;
    }
    const bool f = full; const double s0 = f ? live.startFull : live.startLow, len = f ? live.spb : live.spbLow;
    auto at = [&] (int l, double t) { const auto k = (size_t) std::max (0.0, t); return f ? (k < live.full[(size_t) l].size() ? (double) live.full[(size_t) l][k] : 0.0) : (k < live.low[(size_t) l].size() ? live.low[(size_t) l][k] : 0.0); };
    const int W = (int) r.getWidth(); double pk = 1e-4, ps = 1e-4; const double per = len / W; const int sub = f ? juce::jlimit (1, 64, (int) std::ceil (per)) : 1;
    std::array<std::vector<std::pair<float, float>>, 4> mm; for (auto& v : mm) v.assign ((size_t) W + 1, { 0, 0 });
    for (int x = 0; x <= W; ++x) for (int k = 0; k < sub; ++k)
    {
        double sum = 0; const double t = s0 + (x + (double) k / sub) * per;
        for (int l = 0; l < NLANES; ++l) { if (! live.on[(size_t) l]) continue; const double v = at (l, t); sum += v; auto& m = mm[(size_t) l][(size_t) x]; m = k == 0 ? std::pair<float, float> { (float) v, (float) v } : std::pair<float, float> { std::min (m.first, (float) v), std::max (m.second, (float) v) }; pk = std::max (pk, std::abs (v)); }
        auto& m = mm[3][(size_t) x]; m = k == 0 ? std::pair<float, float> { (float) sum, (float) sum } : std::pair<float, float> { std::min (m.first, (float) sum), std::max (m.second, (float) sum) }; ps = std::max (ps, std::abs (sum));
    }
    auto wave = [&] (const std::vector<std::pair<float, float>>& v, juce::Rectangle<float> a, double peak, juce::Colour c, bool fill)
    {
        const float k = a.getHeight() * 0.47f / (float) peak, y0 = a.getCentreY(); juce::Path q;
        if (f) { q.startNewSubPath (a.getX(), y0); for (int x = 0; x <= W; ++x) q.lineTo (a.getX() + (float) x, y0 - v[(size_t) x].second * k); for (int x = W; x >= 0; --x) q.lineTo (a.getX() + (float) x, y0 - v[(size_t) x].first * k); q.closeSubPath(); g.setColour (c.withAlpha (0.55f)); g.fillPath (q); return; }
        for (int x = 0; x <= W; ++x) { const float y = y0 - v[(size_t) x].first * k; if (x == 0) q.startNewSubPath (a.getX(), y); else q.lineTo (a.getX() + (float) x, y); }
        if (fill) { juce::Path z (q); z.lineTo (a.getRight(), y0); z.lineTo (a.getX(), y0); z.closeSubPath(); g.setColour (c.withAlpha (0.16f)); g.fillPath (z); }
        g.setColour (c); g.strokePath (q, juce::PathStrokeType (1.8f));
    };
    for (int l : { (int) SUB, (int) BASS, (int) KICK }) if (live.on[(size_t) l]) wave (mm[(size_t) l], top, pk, cLane[l], true);
    wave (mm[3], bot, ps, cSum, true);

    // mappa della somma: chiaro = si rinforzano, rosso = si cancellano, spento = suona una sola corsia
    g.setColour (cWell); g.fillRect (map); const int bins = std::max (24, W / 6); const double win = live.rate / 50.0; double mx = 1e-12; std::vector<std::array<double, 3>> E ((size_t) bins);
    for (int i = 0; i < bins; ++i)
    {
        const double c = live.startLow + (i + 0.5) * live.spbLow / bins; double ind = 0, su = 0, m1 = 0, m2 = 0; std::array<double, NLANES> e {};
        for (int t = (int) (c - win / 2); t < (int) (c + win / 2); t += 2) { double s = 0; for (int l = 0; l < NLANES; ++l) if (live.on[(size_t) l] && t >= 0 && t < (int) live.low[(size_t) l].size()) { const double v = live.low[(size_t) l][(size_t) t]; s += v; e[(size_t) l] += v * v; } su += s * s; }
        for (double x : e) { ind += x; if (x > m1) { m2 = m1; m1 = x; } else m2 = std::max (m2, x); } E[(size_t) i] = { ind, su, m1 > 0 ? m2 / m1 : 0 }; mx = std::max (mx, ind);
    }
    for (int i = 0; i < bins; ++i)
    {
        const auto& e = E[(size_t) i]; const auto c = juce::Rectangle<float> (map.getX() + map.getWidth() * (float) i / (float) bins, map.getY(), map.getWidth() / (float) bins - 1.0f, map.getHeight());
        if (e[0] < 0.02 * mx) continue; const double dB = 10.0 * std::log10 (std::max (1e-6, e[1] / e[0]));
        g.setColour (e[2] < 0.03 ? cLine : (dB >= 0 ? cSum.withAlpha ((float) juce::jlimit (0.25, 1.0, 0.25 + dB / 3.0)) : cBad.withAlpha ((float) juce::jlimit (0.3, 1.0, 0.3 - dB / 8.0)))); g.fillRect (c);
    }
    g.setFont (lf.font (12)); g.setColour (cMute); g.drawText ("SOMMA", bot.reduced (6, 3), juce::Justification::topRight);

    // linee trascinabili di coda e duck
    float lastTag = -200;
    for (int l : { (int) KICK, (int) BASS, (int) SUB })
    {
        const float x = handleX (l); if (x < 0) continue;
        g.setColour (cLane[l].withAlpha (0.9f)); const float dash[] = { 4, 3 }; g.drawDashedLine ({ x, top.getY(), x, bot.getBottom() }, dash, 2, 1.4f);
        const float ty = std::abs (x - lastTag) < 56 ? top.getBottom() - 17 : top.getY() + 2; lastTag = l == KICK ? x : lastTag; if (l == SUB && std::abs (x - handleX (BASS)) < 4) continue;
        const auto tag = juce::Rectangle<float> (x + 2, ty, 42, 15); g.fillRoundedRectangle (tag, 3); g.setColour (cInk); g.setFont (lf.font (12, true)); g.drawText (l == KICK ? "CODA" : "DUCK", tag, juce::Justification::centred, false);
    }
}

//============================================================================== corsia
static juce::String fmtHz (float v) { return (v < 100 ? juce::String (v, 1) : juce::String (juce::roundToInt (v))) + " Hz"; }
LanePanel::LanePanel (Look& l, PsyPhaseProcessor& pr, int la)
    : lf (l), p (pr), lane (la), col (cLane[la]),
      mute (l, "M", cBad, [this] { return p.laneValue (lane, pMute) > 0.5f; }, [this] { const float v = p.laneValue (lane, pMute) > 0.5f ? 0.0f : 1.0f; p.setLaneParamFromUi (lane, pMute, 0, 1); p.setLaneParamFromUi (lane, pMute, v, 0); p.setLaneParamFromUi (lane, pMute, 0, 2); }),
      solo (l, "S", cSum, [this] { return p.laneValue (lane, pSolo) > 0.5f; }, [this] { const float v = p.laneValue (lane, pSolo) > 0.5f ? 0.0f : 1.0f; p.setLaneParamFromUi (lane, pSolo, 0, 1); p.setLaneParamFromUi (lane, pSolo, v, 0); p.setLaneParamFromUi (lane, pSolo, 0, 2); }),
      pol (l, juce::String::fromUTF8 ("\xc3\x98 180"), col, [this] { return p.laneValue (lane, pPol) > 0.5f; }, [this] { const float v = p.laneValue (lane, pPol) > 0.5f ? 0.0f : 1.0f; p.setLaneParamFromUi (lane, pPol, 0, 1); p.setLaneParamFromUi (lane, pPol, v, 0); p.setLaneParamFromUi (lane, pPol, 0, 2); }),
      steps (l, pr, la, col)
{
    auto add = [&] (int prm, const char* lab, std::function<juce::String (float)> f, const juce::String& tip, bool dial = false)
    {
        Bind b { laneDefs[(size_t) prm], [this, prm] { return p.laneValue (lane, prm); }, [this, prm] (float v, int g) { p.setLaneParamFromUi (lane, prm, v, g); } };
        knobs.push_back (std::make_unique<Knob> (lf, b, lab, col, std::move (f), dial)); knobs.back()->setTooltip (tip); addAndMakeVisible (*knobs.back());
    };
    auto dB = [] (float v) { return num (v, 1, true) + " dB"; };
    add (pPhase, "FASE", [] (float v) { return juce::String (juce::roundToInt (v) % 360) + juce::String::fromUTF8 ("\xc2\xb0"); }, "Ruota la fase alla frequenza indicata sotto. Shift = fine, doppio clic = zero, tasto destro = scrivi il valore", true);
    add (pGain, "VOLUME", dB, "Volume della traccia dopo le correzioni");
    add (pDelay, "RITARDO", [] (float v) { return num (v, 2, true) + " ms"; }, "Sposta la traccia avanti o indietro, fino a 12 ms");
    add (pPFreq, "FASE A", fmtHz, "Frequenza a cui la rotazione di fase e' esatta: mettila sulla fondamentale");
    add (pDepth, la == KICK ? "CODA" : "DUCK", [] (float v) { return v < 0.5f ? juce::String ("OFF") : juce::String (juce::roundToInt (v)) + " %"; }, la == KICK ? "Quanto chiudere la coda della cassa" : "Quanto abbassare questa traccia sotto la cassa");
    add (pLen, "FINO A", [this] (float v) { const double b = p.curBpm; return b > 10 ? juce::String (v * 0.01 * 15000.0 / b, 1) + " ms" : juce::String (juce::roundToInt (v)) + " %"; }, la == KICK ? "Dove la coda e' chiusa. 100% = un sedicesimo" : "Dove la traccia torna piena. 100% = un sedicesimo");
    add (pFade, "SFUMA", [] (float v) { return juce::String (v, 1) + " ms"; }, "Durata della sfumatura");
    add (pHP, "LOW CUT", [] (float v) { return v <= 20.5f ? juce::String ("OFF") : fmtHz (v); }, "Toglie le basse sotto questa frequenza (24 dB/ott)");
    add (pLP, "HIGH CUT", [] (float v) { return v >= 19500 ? juce::String ("OFF") : (v >= 1000 ? juce::String (v / 1000, 1) + " kHz" : fmtHz (v)); }, "Toglie le alte sopra questa frequenza (24 dB/ott)");
    add (pLowG, "BASSE", dB, "Alza o abbassa le basse intorno a BASSE A");
    add (pLowF, "BASSE A", fmtHz, "Frequenza del comando BASSE");
    for (auto* c : { &mute, &solo, &pol }) addAndMakeVisible (c); addAndMakeVisible (steps);
    mute.setTooltip ("Muto"); solo.setTooltip ("Ascolta solo questa traccia nel gruppo"); pol.setTooltip ("Inverte la polarita'"); steps.setTooltip ("Volume dei quattro sedicesimi del quarto. Trascina in verticale, doppio clic = zero");
}
void LanePanel::resized()
{
    const int W = getWidth(); solo.setBounds (W - 36, 9, 26, 22); mute.setBounds (W - 66, 9, 26, 22);
    const int dy = 38, dw = 104; knobs[0]->setBounds ((W - dw) / 2, dy, dw, dw);
    const int sw = (W - dw) / 2 - 8; knobs[1]->setBounds (6, dy, sw, 66); knobs[2]->setBounds (W - sw - 6, dy, sw, 66);
    pol.setBounds (12, dy + 74, sw - 12, 24); knobs[3]->setBounds (W - sw - 6, dy + 60, sw, 0);
    // FASE A come manopola piccola sotto RITARDO
    knobs[2]->setBounds (W - sw - 6, dy - 2, sw, 56); knobs[3]->setBounds (W - sw - 6, dy + 54, sw, 54);
    int y = dy + dw + 12; const int c3 = (W - 12) / 3; for (int i = 0; i < 3; ++i) knobs[(size_t) (4 + i)]->setBounds (6 + i * c3, y, c3, 62);
    y += 68; const int c4 = (W - 12) / 4; for (int i = 0; i < 4; ++i) knobs[(size_t) (7 + i)]->setBounds (6 + i * c4, y, c4, 56);
    y += 62; steps.setBounds (10, y, W - 20, std::max (20, getHeight() - y - 10));
}
void LanePanel::refresh()
{
    for (auto& k : knobs) k->refresh(); mute.refresh(); solo.refresh(); pol.refresh(); steps.refresh();
    juce::String s; if (p.isMaster() && p.haveResult && p.lastResult.freq[(size_t) lane] > 20) s = juce::String (juce::roundToInt (p.lastResult.freq[(size_t) lane])) + " Hz " + juce::String (noteName (p.lastResult.freq[(size_t) lane])).upToFirstOccurrenceOf (" ", false, false);
    const bool here = p.hasSlaves() ? p.shared().lane[(size_t) lane].count > 0 : lane != SUB; if (! here) s = p.hasSlaves() ? "nessuno slave" : "serve lo slave"; if (p.shared().lane[(size_t) lane].count > 1) s = "ruolo doppio!";
    if (s != info) { info = s; repaint(); } const float al = here ? 1.0f : 0.38f; for (auto& k : knobs) k->setAlpha (al); steps.setAlpha (al); pol.setAlpha (al);
}
void LanePanel::paint (juce::Graphics& g)
{
    panel (g, getLocalBounds().toFloat()); g.setColour (col); g.setFont (lf.font (19, true)); g.drawText (laneTitle[lane], 14, 8, 60, 24, juce::Justification::centredLeft);
    g.setColour (cMute); g.setFont (lf.font (13)); g.drawText (info, 66, 9, getWidth() - 140, 24, juce::Justification::centredLeft);
    g.setColour (cLine.withAlpha (0.7f)); for (int y : { 148, 216 }) g.fillRect (12, y, getWidth() - 24, 1);
}

//============================================================================== gruppo
GroupPanel::GroupPanel (Look& l, PsyPhaseProcessor& pr)
    : lf (l), p (pr),
      trig (l, { "1/4", "1/8", "CASSA" }, { cText }, [this] { return (int) p.groupValue (gTrig); }, [this] (int v) { p.setGroupParam (gTrig, 0, 1); p.setGroupParam (gTrig, (float) v, 0); p.setGroupParam (gTrig, 0, 2); }),
      dPhase (l, "FASE", cSum, [this] { return p.groupValue (gDoPhase) > 0.5f; }, [this] { p.setGroupParam (gDoPhase, p.groupValue (gDoPhase) > 0.5f ? 0.0f : 1.0f, 0); }),
      dLevel (l, "VOLUMI", cSum, [this] { return p.groupValue (gDoLevel) > 0.5f; }, [this] { p.setGroupParam (gDoLevel, p.groupValue (gDoLevel) > 0.5f ? 0.0f : 1.0f, 0); }),
      dTail (l, "CODA", cSum, [this] { return p.groupValue (gDoTail) > 0.5f; }, [this] { p.setGroupParam (gDoTail, p.groupValue (gDoTail) > 0.5f ? 0.0f : 1.0f, 0); })
{
    auto add = [&] (int prm, const char* lab, std::function<juce::String (float)> f, const juce::String& tip)
    {
        Bind b { groupDefs[(size_t) prm], [this, prm] { return p.groupValue (prm); }, [this, prm] (float v, int g) { p.setGroupParam (prm, v, g); } };
        knobs.push_back (std::make_unique<Knob> (lf, b, lab, cText, std::move (f), false)); knobs.back()->setTooltip (tip); addAndMakeVisible (*knobs.back());
    };
    auto dB = [] (float v) { return num (v, 1, true) + " dB"; }; auto off = [] (float v) { return v > -0.05f ? juce::String ("OFF") : num (v, 1) + " dB"; };
    add (gTarget, "BASSO", dB, "Quanto deve stare il basso rispetto alla cassa, sulle basse. Lo usa AUTO");
    add (gGrid, "GRIGLIA", [] (float v) { return num (v, 1, true) + " ms"; }, "Sposta coda, duck e passi se la cassa non cade sul quarto. AUTO la trova da solo");
    add (gSplit, "CONFINE", [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }, "Solo senza slave: dove finisce la zona cassa e inizia la zona basso");
    add (gClamp, "TETTO SUB", off, "Limita la banda sotto i 140 Hz: cassa e basso non superano questo livello");
    add (gMono, "MONO", [] (float v) { return v <= 20.5f ? juce::String ("OFF") : juce::String (juce::roundToInt (v)) + " Hz"; }, "Mette in mono tutto quello che sta sotto questa frequenza");
    add (gClip, "CLIP", off, "Clip morbido sul gruppo");
    add (gOut, "USCITA", dB, "Volume finale del gruppo");
    for (auto* c : { &dPhase, &dLevel, &dTail }) { addAndMakeVisible (c); c->setTooltip ("Scegli cosa puo' cambiare AUTO"); } addAndMakeVisible (trig); trig.setTooltip ("Da dove partono coda e duck: dalla griglia di Cubase o dall'attacco della cassa (serve lo slave KICK)");
}
void GroupPanel::resized()
{
    const int W = getWidth(), w3 = (W - 20) / 3; dPhase.setBounds (10, 58, w3 - 4, 24); dLevel.setBounds (12 + w3, 58, w3 - 4, 24); dTail.setBounds (14 + 2 * w3, 58, w3 - 4, 24);
    trig.setBounds (10, 114, W - 20, 24); for (int i = 0; i < 3; ++i) knobs[(size_t) i]->setBounds (10 + i * w3, 158, w3, 66);
    const int w4 = (W - 12) / 4; for (int i = 0; i < 4; ++i) knobs[(size_t) (3 + i)]->setBounds (6 + i * w4, 234, w4, 62);
}
void GroupPanel::refresh()
{
    for (auto& k : knobs) k->refresh(); trig.refresh(); dPhase.refresh(); dLevel.refresh(); dTail.refresh(); knobs[2]->setAlpha (p.hasSlaves() ? 0.38f : 1.0f);
    juce::String s; if (p.hasSlaves()) { s = "slave:"; for (int i = 0; i < NLANES; ++i) if (p.shared().lane[(size_t) i].count > 0) s << " " << juce::String (laneTitle[i]).toLowerCase(); } else s = "solo gruppo";
    const float o = p.meterOut, r = p.clampGr; if (s != status || std::abs (o - out) > 0.002f || std::abs (r - gr) > 0.05f) { status = s; out = o; gr = r; repaint(); }
}
void GroupPanel::paint (juce::Graphics& g)
{
    panel (g, getLocalBounds().toFloat()); g.setColour (cText); g.setFont (lf.font (19, true)); g.drawText ("GRUPPO", 14, 8, 90, 24, juce::Justification::centredLeft);
    g.setColour (cMute); g.setFont (lf.font (13)); g.drawText (status, 96, 9, getWidth() - 106, 24, juce::Justification::centredLeft);
    g.setFont (lf.font (12)); g.drawText ("AUTO CORREGGE", 12, 40, 200, 16, juce::Justification::left); g.drawText ("TRIGGER DI CODA E DUCK", 12, 96, 220, 16, juce::Justification::left);
    g.setColour (cLine.withAlpha (0.7f)); for (int y : { 148, 228 }) g.fillRect (12, y, getWidth() - 24, 1);
    const auto m = juce::Rectangle<float> (12, (float) getHeight() - 36, (float) getWidth() - 24, 8); g.setColour (cWell); g.fillRoundedRectangle (m, 3);
    const float dB = juce::Decibels::gainToDecibels (out, -60.0f), n = juce::jlimit (0.0f, 1.0f, (dB + 48.0f) / 51.0f); g.setColour (dB > 0 ? cBad : cText); if (n > 0.01f) g.fillRoundedRectangle (m.withWidth (m.getWidth() * n), 3);
    g.setColour (cMute); g.setFont (lf.font (12)); g.drawText (dB <= -59 ? juce::String ("uscita -") : "uscita " + juce::String (dB, 1) + " dB", 12, getHeight() - 24, 120, 16, juce::Justification::left);
    if (p.groupValue (gClamp) < -0.05f) g.drawText ("tetto " + num (gr, 1) + " dB", getWidth() - 132, getHeight() - 24, 120, 16, juce::Justification::right);
}

//============================================================================== misure
FitPanel::FitPanel (Look& l, PsyPhaseProcessor& pr, Live& li) : lf (l), p (pr), live (li) {}
void FitPanel::paint (juce::Graphics& g)
{
    panel (g, getLocalBounds().toFloat()); const int W = getWidth(); const bool v = live.valid; const auto& m = live.m; const bool cmp = p.haveResult && p.lastResult.ok, sl = p.hasSlaves(); const auto& b = p.lastResult.before;
    auto vol = [] (const Metrics& x) { return 100.0 * std::max (0.0, 1.0 - x.volErrDb / 8.0); }; const float now = sl ? live.fit : (float) vol (m);
    g.setColour (cMute); g.setFont (lf.font (13)); g.drawText (sl ? "INCASTRO CASSA E BASSO" : "EQUILIBRIO DEI PASSI", 16, 10, W - 32, 18, juce::Justification::left);
    g.setColour (! v ? cLine : (now > 85 ? cSum : (now > 60 ? cText : cBad))); g.setFont (lf.font (66, true)); const auto big = v ? juce::String (juce::roundToInt (now)) : juce::String ("--"); g.drawText (big, 14, 26, 130, 64, juce::Justification::left);
    if (cmp) { g.setColour (cMute); g.setFont (lf.font (13)); g.drawText ("prima di AUTO", W - 126, 38, 110, 18, juce::Justification::right); g.setFont (lf.font (26, true)); g.drawText (juce::String (juce::roundToInt (sl ? b.fit() : vol (b))), W - 126, 54, 110, 28, juce::Justification::right); }
    const int y0 = 102, rh = 49;
    auto row = [&] (int i, const juce::String& name, const juce::String& val, const juce::String& bef, bool bad)
    {
        const int y = y0 + i * rh; g.setColour (cLine.withAlpha (0.7f)); g.fillRect (16, y - 5, W - 32, 1); g.setColour (cText); g.setFont (lf.font (14)); g.drawText (name, 16, y, 150, 20, juce::Justification::left);
        g.setColour (bad ? cBad : cText); g.setFont (lf.font (17, true)); g.drawText (val, W - 126, y - 1, 110, 21, juce::Justification::right); if (cmp) { g.setColour (cMute); g.setFont (lf.font (12)); g.drawText ("prima " + bef, W - 126, y + 20, 110, 15, juce::Justification::right); }
    };
    if (sl)
    {
        row (0, "Fase", v ? num ((float) m.corr, 2, true) : "--", num ((float) b.corr, 2, true), v && m.corr < 0.2);
        row (1, "Cancellazione", v ? num ((float) m.cancelDb, 1) + " dB" : "--", num ((float) b.cancelDb, 1) + " dB", v && m.cancelDb < -3);
    }
    else                                                    // dalla sola somma la fase fra le tracce non si puo' leggere
        for (int i = 0; i < 2; ++i) { const int y = y0 + i * rh; g.setColour (cLine.withAlpha (0.7f)); g.fillRect (16, y - 5, W - 32, 1); g.setColour (cMute); g.setFont (lf.font (14)); g.drawText (i == 0 ? "Fase" : "Cancellazione", 16, y, 120, 20, juce::Justification::left); g.drawText ("servono gli slave", W - 146, y, 130, 20, juce::Justification::right); }
    row (2, "Scarto volumi", v ? num ((float) m.volErrDb, 1) + " dB" : "--", num ((float) b.volErrDb, 1) + " dB", v && m.volErrDb > 3);
    if (! sl) return;
    // correlazione: -1 sinistra, +1 destra
    const auto r = juce::Rectangle<float> (16, (float) y0 + 25, (float) W - 150, 7); g.setColour (cWell); g.fillRoundedRectangle (r, 3); g.setColour (cLine); g.fillRect (r.getCentreX() - 0.5f, r.getY() - 2, 1.0f, r.getHeight() + 4);
    if (v) { const float x = r.getCentreX() + (float) m.corr * r.getWidth() * 0.5f; g.setColour (m.corr < 0 ? cBad : cSum); g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (std::min (x, r.getCentreX()), r.getY(), std::max (x, r.getCentreX()), r.getBottom()), 3); }
}

AutoButton::AutoButton (Look& l, PsyPhaseProcessor& pr) : lf (l), p (pr) { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTooltip ("Ascolta due battute, misura cassa, basso e sub e imposta le correzioni"); }
void AutoButton::paint (juce::Graphics& g)
{
    using S = PsyPhaseProcessor::AutoState; const auto s = p.autoState(); const auto r = getLocalBounds().toFloat(); const bool run = s == S::waitPlay || s == S::listening || s == S::thinking;
    g.setColour (run ? cWell : cSum); g.fillRoundedRectangle (r, 5);
    if (run) { g.setColour (cSum.withAlpha (0.35f)); const float w = s == S::thinking ? 1.0f : p.autoProgress(); g.fillRoundedRectangle (r.withWidth (std::max (8.0f, r.getWidth() * w)), 5); g.setColour (cSum); g.drawRoundedRectangle (r.reduced (0.75f), 5, 1.5f); }
    g.setColour (run ? cText : cInk); g.setFont (lf.font (16, true)); g.drawText (s == S::waitPlay ? "PREMI PLAY" : s == S::listening ? "ASCOLTO..." : s == S::thinking ? "CALCOLO..." : "AUTO ALLINEA", getLocalBounds(), juce::Justification::centred);
}
void AutoButton::mouseUp (const juce::MouseEvent& e) { using S = PsyPhaseProcessor::AutoState; if (! contains (e.getPosition())) return; const auto s = p.autoState(); if (s == S::waitPlay || s == S::listening) p.cancelAuto(); else p.startAuto(); repaint(); }

MessageBar::MessageBar (Look& l, PsyPhaseProcessor& pr) : lf (l), p (pr) {}
void MessageBar::refresh()
{
    juce::StringArray m; auto& L = p.shared();
    if (p.isMaster())
    {
        if (L.masterCount > 1) m.add ("Ci sono due master sullo stesso LINK: lasciane uno solo.");
        for (int i = 0; i < NLANES; ++i) if (L.lane[(size_t) i].count > 1) m.add (juce::String ("Due slave con ruolo ") + laneTitle[i] + ": comanda solo il primo. Raggruppa le tracce o cambia ruolo.");
        if (p.haveResult) for (auto& n : p.lastResult.notes) m.add (juce::String::fromUTF8 (n.c_str()));
        if (p.groupValue (gTrig) > 1.5f && L.lateKick > 20) m.add ("Alcuni blocchi della cassa arrivano in ritardo: usa il trigger 1/4 oppure abbassa ASIO-Guard.");
        if (m.isEmpty()) m.add (p.haveResult && p.lastResult.ok ? "Fatto. Confronta con PRIMA / DOPO, poi rifinisci a mano dove serve." : p.hasSlaves() ? "Fai suonare cassa e basso, poi premi AUTO ALLINEA." : "Per correggere la fase metti PsyPhase anche su cassa, basso e sub: si collegano da soli.");
    }
    else m.add (p.linkedToMaster() ? "Collegato: comandi e AUTO sono anche nel master, sul gruppo." : "Nessun master su questo LINK: metti PsyPhase sul gruppo cassa basso.");
    if (serial != p.resultSerial) { serial = p.resultSerial; idx = 0; }
    if (m != msgs) { msgs = m; idx = std::min (idx, msgs.size() - 1); repaint(); }
}
void MessageBar::mouseUp (const juce::MouseEvent&) { if (msgs.size() > 1) { idx = (idx + 1) % msgs.size(); repaint(); } }
void MessageBar::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds(); g.setColour (cWell); g.fillRoundedRectangle (r.toFloat(), 5); if (msgs.isEmpty()) return; int right = 12;
    if (msgs.size() > 1) { g.setColour (cSum); g.setFont (lf.font (13, true)); g.drawText (juce::String (idx + 1) + "/" + juce::String (msgs.size()) + " avanti", r.reduced (12, 0), juce::Justification::centredRight); right = 90; }
    g.setColour (cText); g.setFont (lf.font (14)); g.drawFittedText (msgs[idx], r.withTrimmedLeft (12).withTrimmedRight (right), juce::Justification::centredLeft, 2, 0.9f);
}
} // namespace ui

//============================================================================== finestra
using namespace ui;
PsyPhaseEditor::PsyPhaseEditor (PsyPhaseProcessor& pr)
    : AudioProcessorEditor (pr), p (pr), content (*this),
      role (lf, { "GRUPPO", "KICK", "BASS", "SUB" }, { cText, cLane[0], cLane[1], cLane[2] }, [this] { return p.hubRole(); }, [this] (int r) { p.setRole (r, true); }),
      link (lf, { "A", "B", "C", "D" }, { cText }, [this] { return p.hubLink(); }, [this] (int l) { p.setLink (l); }),
      compare (lf, { "PRIMA", "DOPO" }, { cBad, cText }, [this] { return p.groupValue (gCompare) > 0.5f ? 0 : 1; }, [this] (int k) { const float v = k == 0 ? 1.0f : 0.0f; p.setGroupParam (gCompare, 0, 1); p.setGroupParam (gCompare, v, 0); p.setGroupParam (gCompare, 0, 2); }),
      undo (lf, "ANNULLA", cText, [] { return false; }, [this] { p.undoAuto(); }),
      autoB (lf, pr), scope (lf, pr, live), fit (lf, pr, live), bar (lf, pr), group (lf, pr)
{
    setLookAndFeel (&lf); addAndMakeVisible (content);
    for (int i = 0; i < NLANES; ++i) { lanes[(size_t) i] = std::make_unique<LanePanel> (lf, p, i); content.addChildComponent (*lanes[(size_t) i]); }
    for (auto* c : std::initializer_list<juce::Component*> { &role, &link, &scope, &bar }) content.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &compare, &undo, &autoB, &fit, &group }) content.addChildComponent (c);
    role.setTooltip ("Cosa c'e' su questa traccia"); link.setTooltip ("Le istanze con la stessa lettera si parlano. Usa lettere diverse per gruppi diversi"); compare.setTooltip ("PRIMA: senti cassa e basso senza correzioni"); undo.setTooltip ("Torna ai valori prima dell'ultimo AUTO");
    layoutFor (p.hubRole()); setResizable (true, true); startTimerHz (20);
}
PsyPhaseEditor::~PsyPhaseEditor() { stopTimer(); setLookAndFeel (nullptr); }

void PsyPhaseEditor::layoutFor (int r)
{
    shownRole = r; const bool m = r == 0; const float scale = getWidth() > 0 ? (float) getWidth() / (float) baseW : 1.0f; baseW = m ? 1120 : 700; baseH = m ? 716 : 452;
    for (int i = 0; i < NLANES; ++i) { lanes[(size_t) i]->setVisible (m || r == i + 1); lanes[(size_t) i]->setBounds (m ? juce::Rectangle<int> (12 + i * 274, 360, 266, 344) : juce::Rectangle<int> (12, 60, 266, 344)); }
    for (auto* c : std::initializer_list<juce::Component*> { &compare, &undo, &autoB, &fit, &group }) c->setVisible (m);
    if (m)
    {
        role.setBounds (186, 14, 268, 28); link.setBounds (512, 14, 112, 28); undo.setBounds (658, 14, 88, 28); compare.setBounds (756, 14, 150, 28); autoB.setBounds (920, 10, 188, 36);
        scope.setBounds (12, 58, 814, 258); fit.setBounds (834, 58, 274, 258); bar.setBounds (12, 324, 1096, 28); group.setBounds (834, 360, 274, 344);
    }
    else { role.setBounds (178, 14, 268, 28); link.setBounds (504, 14, 112, 28); scope.setBounds (286, 60, 402, 344); bar.setBounds (12, 412, 676, 28); }
    if (auto* c = getConstrainer()) { c->setFixedAspectRatio ((double) baseW / baseH); c->setSizeLimits (baseW * 7 / 10, baseH * 7 / 10, baseW * 2, baseH * 2); }
    setSize (juce::roundToInt ((float) baseW * scale), juce::roundToInt ((float) baseH * scale)); resized();
}
void PsyPhaseEditor::resized() { content.setBounds (0, 0, baseW, baseH); content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW, (float) getHeight() / (float) baseH)); }
void PsyPhaseEditor::paint (juce::Graphics& g) { g.fillAll (cBg); }
void PsyPhaseEditor::paintContent (juce::Graphics& g)
{
    // marchio: due onde che si mettono in fase
    for (int k = 0; k < 2; ++k) { juce::Path w; for (int i = 0; i <= 34; ++i) { const float t = (float) i / 34.0f, a = (1.0f - t) * 2.4f * (float) k, y = 28.0f - 8.0f * std::sin (t * 12.56f + a); if (i == 0) w.startNewSubPath (14, y); else w.lineTo (14.0f + (float) i, y); } g.setColour (cLane[k]); g.strokePath (w, juce::PathStrokeType (2.2f)); }
    g.setColour (cText); g.setFont (lf.font (23, true)); g.drawText ("PsyPhase", 56, 14, 120, 28, juce::Justification::left);
    g.setColour (cMute); g.setFont (lf.font (13)); g.drawText ("LINK", shownRole == 0 ? 470 : 462, 14, 40, 28, juce::Justification::centredLeft);
}
void PsyPhaseEditor::timerCallback()
{
    if (p.hubRole() != shownRole) layoutFor (p.hubRole());
    role.refresh(); link.refresh(); compare.refresh(); undo.enabled = p.canUndo(); if ((frame % 5) == 0) undo.repaint();
    for (auto& l : lanes) if (l->isVisible()) l->refresh();
    if (group.isVisible()) group.refresh(); bar.refresh(); if (autoB.isVisible()) autoB.repaint();
    if (live.update (p, scope.full)) { scope.repaint(); fit.repaint(); } else if (frame % 10 == 0) { scope.repaint(); fit.repaint(); }
    ++frame;
}

#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace psy;

const char* const lanePrefix[NLANES] = { "k_", "b_", "s_" };

const std::array<ParamDef, NLP> laneDefs { {
    { "gain",  "Volume",        -24.0f, 12.0f,  0.0f,   0.1f, 0 },
    { "pol",   "Polarita",        0.0f, 1.0f,   0.0f,   1.0f, 0 },
    { "delay", "Ritardo ms",    -12.0f, 12.0f,  0.0f,   0.01f, 0 },
    { "phase", "Fase",            0.0f, 360.0f, 0.0f,   0.5f, 0 },
    { "pfreq", "Fase Hz",        30.0f, 200.0f, 50.0f,  0.1f, 70.0f },
    { "hp",    "Taglio bassi",   20.0f, 400.0f, 20.0f,  0.1f, 90.0f },
    { "lp",    "Taglio alti",    50.0f, 20000.0f, 20000.0f, 1.0f, 1000.0f },
    { "lowg",  "Peso dB",       -12.0f, 12.0f,  0.0f,   0.1f, 0 },
    { "lowf",  "Peso Hz",        30.0f, 200.0f, 55.0f,  0.1f, 70.0f },
    { "depth", "Coda/Duck",       0.0f, 100.0f, 0.0f,   1.0f, 0 },
    { "len",   "Lunghezza",      20.0f, 400.0f, 100.0f, 0.5f, 110.0f },
    { "fade",  "Sfumatura ms",    1.0f, 40.0f,  10.0f,  0.1f, 10.0f },
    { "st1",   "Passo 1",        -9.0f, 9.0f,   0.0f,   0.1f, 0 },
    { "st2",   "Passo 2",        -9.0f, 9.0f,   0.0f,   0.1f, 0 },
    { "st3",   "Passo 3",        -9.0f, 9.0f,   0.0f,   0.1f, 0 },
    { "st4",   "Passo 4",        -9.0f, 9.0f,   0.0f,   0.1f, 0 },
    { "mute",  "Muto",            0.0f, 1.0f,   0.0f,   1.0f, 0 },
    { "solo",  "Solo",            0.0f, 1.0f,   0.0f,   1.0f, 0 } } };

const std::array<ParamDef, NGP> groupDefs { {
    { "m_trig",    "Trigger",            0.0f, 2.0f,   0.0f,   1.0f, 0 },
    { "m_split",   "Confine cassa/basso",50.0f, 200.0f, 100.0f, 0.5f, 0 },
    { "m_grid",    "Griglia ms",        -40.0f, 40.0f, 0.0f,   0.1f, 0 },
    { "m_target",  "Basso vs cassa",    -12.0f, 6.0f,  -2.0f,  0.1f, 0 },
    { "m_clamp",   "Tetto sub",         -30.0f, 0.0f,  0.0f,   0.1f, 0 },
    { "m_mono",    "Mono sotto Hz",      20.0f, 300.0f, 20.0f, 1.0f, 100.0f },
    { "m_clip",    "Clip",              -12.0f, 0.0f,  0.0f,   0.1f, 0 },
    { "m_out",     "Uscita",            -24.0f, 12.0f, 0.0f,   0.1f, 0 },
    { "m_compare", "Prima/Dopo",          0.0f, 1.0f,  0.0f,   1.0f, 0 },
    { "m_dophase", "Auto fase",           0.0f, 1.0f,  1.0f,   1.0f, 0 },
    { "m_dolevel", "Auto volumi",         0.0f, 1.0f,  1.0f,   1.0f, 0 },
    { "m_dotail",  "Auto coda e duck",    0.0f, 1.0f,  1.0f,   1.0f, 0 } } };

//==============================================================================
struct PsyPhaseProcessor::Worker : juce::Thread
{
    Worker (AnaInput&& i) : juce::Thread ("PsyPhase AUTO"), in (std::move (i)) {}
    ~Worker() override { stopThread (20000); }
    void run() override { out = analyse (in); ready = true; }
    AnaInput in; AnaResult out; std::atomic<bool> ready { false };
};

juce::AudioProcessorValueTreeState::ParameterLayout PsyPhaseProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto make = [] (const juce::String& pid, const juce::String& name, const ParamDef& d)
    {
        juce::NormalisableRange<float> r (d.lo, d.hi, d.step);
        if (d.skewMid > 0) r.setSkewForCentre (d.skewMid);
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { pid, 1 }, name, r, d.def);
    };
    static const char* laneName[] = { "Kick ", "Bass ", "Sub " };
    for (int i = 0; i < NLANES; ++i)
    {
        auto g = std::make_unique<juce::AudioProcessorParameterGroup> (juce::String (lanePrefix[i]) + "grp", juce::String (laneName[i]).trim(), "|");
        for (auto& d : laneDefs) g->addChild (make (juce::String (lanePrefix[i]) + d.id, juce::String (laneName[i]) + d.name, d));
        l.add (std::move (g));
    }
    auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("m_grp", "Gruppo", "|");
    for (auto& d : groupDefs) g->addChild (make (d.id, d.name, d));
    l.add (std::move (g));
    return l;
}

PsyPhaseProcessor::PsyPhaseProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PSYPHASE", layout())
{
    id = hub->newId();
    for (int i = 0; i < NLANES; ++i) for (int p = 0; p < NLP; ++p) lp[(size_t) i][(size_t) p] = apvts.getRawParameterValue (juce::String (lanePrefix[i]) + laneDefs[(size_t) p].id);
    for (int p = 0; p < NGP; ++p) gp[(size_t) p] = apvts.getRawParameterValue (groupDefs[(size_t) p].id);
    // prima istanza = gruppo, le successive prendono il primo ruolo libero (poi decide il nome traccia o l'utente)
    int r = 0;
    if (hub->roleTaken (0, 0, id)) { r = 1; for (int k = 1; k <= 3; ++k) if (! hub->roleTaken (0, k, id)) { r = k; break; } }
    role = r;
    hub->add (this);
    startTimerHz (20);
}

PsyPhaseProcessor::~PsyPhaseProcessor()
{
    stopTimer();
    hub->remove (this);
    worker.reset();
}

bool PsyPhaseProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return (o == juce::AudioChannelSet::mono() || o == juce::AudioChannelSet::stereo()) && l.getMainInputChannelSet() == o;
}

void PsyPhaseProcessor::prepareToPlay (double rate, int)
{
    sr = rate;
    for (int i = 0; i < NLANES; ++i) lanes[(size_t) i].prepare (sr, i);
    through.prepare (sr, BASS); groupDsp.prepare (sr); onset.prepare (sr);
    tapA.assign (kChunk, 0); tapB.assign (kChunk, 0); monoIn.assign (kChunk, 0); split.setSize (2, kChunk);
    setLatencySamples (latencyFor (sr));
}

//============================================================================== valori
LaneVals PsyPhaseProcessor::ownVals (int l) const { LaneVals v; for (int p = 0; p < NLP; ++p) v[p] = lp[(size_t) l][(size_t) p]->load (std::memory_order_relaxed); return v; }
LaneVals PsyPhaseProcessor::readVals (const LaneShared& s) { LaneVals v; for (int p = 0; p < NLP; ++p) v[p] = s.vals[(size_t) p].load (std::memory_order_relaxed); return v; }

void PsyPhaseProcessor::publish (LinkShared& L)
{
    for (int i = 0; i < NLANES; ++i) { for (int p = 0; p < NLP; ++p) L.lane[(size_t) i].vals[(size_t) p].store (lp[(size_t) i][(size_t) p]->load (std::memory_order_relaxed), std::memory_order_relaxed); L.lane[(size_t) i].fromSlave = false; }
    L.trig = (int) groupValue (gTrig); L.compare = groupValue (gCompare) > 0.5f; L.gridMs = groupValue (gGrid);
    const auto k = (float) (0.001 * sr); L.phi = phi.load() * k; for (int i = 0; i < NLANES; ++i) L.pdc[(size_t) i] = pdc[(size_t) i].load() * k;
}

float PsyPhaseProcessor::laneValue (int l, int p)
{
    if (! isMaster() && linkedToMaster()) return shared().lane[(size_t) l].vals[(size_t) p].load();
    return lp[(size_t) l][(size_t) p]->load();
}

static void setParam (juce::RangedAudioParameter* p, float v, int gesture)
{
    if (p == nullptr) return;
    if (gesture == 1) p->beginChangeGesture();
    else if (gesture == 2) p->endChangeGesture();
    else p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void PsyPhaseProcessor::setLaneParamFromUi (int l, int p, float v, int gesture)
{
    if (! isMaster() && linkedToMaster() && hub->withMaster (link, [&] (HubMember& m) { m.setLaneParamFromUi (l, p, v, gesture); })) return;
    setParam (apvts.getParameter (juce::String (lanePrefix[l]) + laneDefs[(size_t) p].id), v, gesture);
}
void PsyPhaseProcessor::setGroupParam (int p, float v, int gesture) { setParam (apvts.getParameter (groupDefs[(size_t) p].id), v, gesture); }

void PsyPhaseProcessor::pushOwnLane (int l, const LaneVals& v)
{
    for (int p = 0; p < NLP; ++p)
        if (std::abs (lp[(size_t) l][(size_t) p]->load() - v[p]) > 1.0e-4f)
        {
            auto* prm = apvts.getParameter (juce::String (lanePrefix[l]) + laneDefs[(size_t) p].id);
            setParam (prm, 0, 1); setParam (prm, v[p], 0); setParam (prm, 0, 2);
        }
}

//============================================================================== ruolo
void PsyPhaseProcessor::setRole (int r, bool byUser)
{
    if (byUser) roleChosen = true;
    r = juce::jlimit (0, 3, r);
    if (r == role.load()) return;
    if (state != AutoState::idle) cancelAuto();
    auto& L = shared(); if (isMaster() && L.masterReady == id) L.masterReady = 0;
    role = r; hub->changed(); hadMaster = false;
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}
void PsyPhaseProcessor::setLink (int l)
{
    l = juce::jlimit (0, Hub::NLINKS - 1, l); if (l == link.load()) return;
    if (state != AutoState::idle) cancelAuto();
    if (isMaster() && shared().masterReady == id) shared().masterReady = 0;
    link = l; hub->changed(); hadMaster = false;
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void PsyPhaseProcessor::updateTrackProperties (const TrackProperties& t)
{
    if (roleChosen || stateRestored || ! t.name.has_value()) return;
    const auto n = t.name->toLowerCase();
    const bool k = n.contains ("kick") || n.contains ("cassa") || n.contains ("bd "), b = n.contains ("bass"), s = n.contains ("sub");
    const bool g = n.contains ("group") || n.contains ("gruppo") || n.contains ("bus") || (k && (b || s));
    if (g) setRole (0, false); else if (s) setRole (SUB + 1, false); else if (b) setRole (BASS + 1, false); else if (k) setRole (KICK + 1, false);
}

//============================================================================== audio
void PsyPhaseProcessor::fillCtx (EnvCtx& e, LinkShared& L, int lane, const LaneVals& kick)
{
    const float pk = L.pdc[KICK].load(), pl = L.pdc[(size_t) lane].load();
    e.phi = L.phi.load() + L.gridMs.load() * 0.001 * sr + pk - pl;
    e.kickDelay = L.compare ? 0.0 : std::round (kick[pDelay] * 0.001 * sr);
    const int tr = L.trig.load(); e.rate = tr == 1 ? 0.5 : 1.0;
    e.bypass = e.bypass || L.compare;
    e.onsets = nullptr; e.numOnsets = 0;
}

void PsyPhaseProcessor::runSlave (float* const* io, int nch, int n, const EnvCtx& base, LinkShared& L, int lane)
{
    auto& S = L.lane[(size_t) lane]; const bool mine = S.owner.load() == id, led = L.hasMaster();
    LaneVals v = led ? readVals (S) : ownVals (lane);
    if (! led && mine) { for (int p = 0; p < NLP; ++p) S.vals[(size_t) p].store (v[p], std::memory_order_relaxed); S.fromSlave = true; }
    EnvCtx e = base; fillCtx (e, L, lane, readVals (L.lane[KICK]));

    if (lane == KICK && mine)
    {
        if (e.label != expectLabel) { S.onsets.jump(); onset.last = INT64_MIN / 2; }
        for (int i = 0; i < n; ++i)
        {
            const double x = nch > 1 ? 0.5 * (io[0][i] + io[1][i]) : io[0][i];
            if (onset.tick (x, e.label + i)) S.onsets.push (e.label + i);
        }
    }
    expectLabel = e.label + n;

    if (L.trig.load() == 2 && e.playing && L.lane[KICK].count > 0)
    {
        // trigger dall'audio della cassa: grazie alla latenza (12 ms) la cassa e' gia' nota quando serve
        const int64_t toKick = (int64_t) std::lround (L.pdc[(size_t) lane].load() - L.pdc[KICK].load());
        const int64_t pre = (int64_t) (0.002 * sr), cEnd = e.label + n - lanes[(size_t) lane].latency();
        if (lane == KICK || L.lane[KICK].pre.headPos.load (std::memory_order_acquire) >= cEnd + toKick + 1)
        {
            e.numOnsets = L.lane[KICK].onsets.collect (cEnd + toKick - (int64_t) (4 * sr), cEnd + toKick + pre + n, -toKick, onsetTmp.data(), (int) onsetTmp.size());
            e.onsets = onsetTmp.data();
        }
        else L.lateKick.fetch_add (1, std::memory_order_relaxed);             // in ritardo: per questo blocco vale la griglia
    }

    bool anySolo = false; for (auto& l : L.lane) anySolo = anySolo || (l.count > 0 && l.vals[pSolo] > 0.5f);
    e.muted = v[pMute] > 0.5f || (anySolo && v[pSolo] < 0.5f);
    auto& d = lanes[(size_t) lane];
    d.process (io, nch, n, v, e, tapA.data(), tapB.data());
    if (mine)
    {
        const int ep = L.epoch.load();
        if (e.playing) { S.pre.write (e.label, tapA.data(), n, ep); S.post.write (e.label - d.latency(), tapB.data(), n, ep); }
        float pk = S.peak.load() * 0.9f; for (int i = 0; i < n; ++i) pk = std::max (pk, std::abs (tapB[(size_t) i])); S.peak = pk;
    }
}

void PsyPhaseProcessor::runMaster (float* const* io, int nch, int n, const EnvCtx& base, LinkShared& L)
{
    const bool mine = L.master.load() == id, solo = ! hasSlaves(); const int ep = L.epoch.load();
    if (mine && L.masterReady == id) publish (L);
    for (int i = 0; i < n; ++i) monoIn[(size_t) i] = nch > 1 ? 0.5f * (io[0][i] + io[1][i]) : io[0][i];
    if (mine && base.playing) L.group.write (base.label, monoIn.data(), n, ep);

    if (! solo || ! mine) { EnvCtx e = base; e.bypass = true; through.process (io, nch, n, neutral, e, nullptr, nullptr); }
    else
    {
        // solo gruppo: divide il segnale nel tempo in zona cassa e zona basso, le corregge e le risomma
        const LaneVals vk = ownVals (KICK), vb = ownVals (BASS); EnvCtx ek = base, eb = base;
        fillCtx (ek, L, KICK, vk); fillCtx (eb, L, BASS, vk);
        const double phiS = ek.phi, splitS = groupValue (gSplit) * 0.01 * base.spb * 0.25; float* kp[2] = { split.getWritePointer (0), split.getWritePointer (1) };
        for (int i = 0; i < n; ++i)
        {
            double w = 0; if (base.playing) { const double q = (base.ppq + (i - phiS) / base.spb) / ek.rate, P = ek.rate * base.spb, x = (q - std::floor (q)) * P; w = splitWindow (x, P - x, splitS, sr); }
            for (int c = 0; c < nch; ++c) { kp[c][i] = (float) (io[c][i] * w); io[c][i] -= kp[c][i]; }
        }
        const bool sk = vk[pSolo] > 0.5f, sb = vb[pSolo] > 0.5f; ek.muted = vk[pMute] > 0.5f || (sb && ! sk); eb.muted = vb[pMute] > 0.5f || (sk && ! sb);
        const int D = lanes[KICK].latency();
        lanes[KICK].process (kp, nch, n, vk, ek, tapA.data(), tapB.data());
        if (base.playing) { L.lane[KICK].pre.write (base.label, tapA.data(), n, ep); L.lane[KICK].post.write (base.label - D, tapB.data(), n, ep); }
        float pk = L.lane[KICK].peak.load() * 0.9f; for (int i = 0; i < n; ++i) pk = std::max (pk, std::abs (tapB[(size_t) i])); L.lane[KICK].peak = pk;
        lanes[BASS].process (io, nch, n, vb, eb, tapA.data(), tapB.data());
        if (base.playing) { L.lane[BASS].pre.write (base.label, tapA.data(), n, ep); L.lane[BASS].post.write (base.label - D, tapB.data(), n, ep); }
        pk = L.lane[BASS].peak.load() * 0.9f; for (int i = 0; i < n; ++i) pk = std::max (pk, std::abs (tapB[(size_t) i])); L.lane[BASS].peak = pk;
        for (int c = 0; c < nch; ++c) juce::FloatVectorOperations::add (io[c], kp[c], n);
    }
    GroupVals g; g.clamp = groupValue (gClamp); g.mono = groupValue (gMono); g.clip = groupValue (gClip); g.out = groupValue (gOut);
    groupDsp.process (io, nch, n, g, base.bypass || groupValue (gCompare) > 0.5f);
    clampGr = groupDsp.grDb;
}

void PsyPhaseProcessor::run (juce::AudioBuffer<float>& b, bool hostBypass)
{
    juce::ScopedNoDenormals nd;
    const int n = b.getNumSamples(), nch = std::min (2, b.getNumChannels()); if (n == 0 || nch == 0) return;
    EnvCtx e; double bpm = 120; e.label = freeLabel;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            e.playing = pos->getIsPlaying(); bpm = pos->getBpm().orFallback (120.0); if (bpm < 10.0) bpm = 120.0;
            if (auto t = pos->getTimeInSamples()) e.label = *t;
            if (auto q = pos->getPpqPosition()) e.ppq = *q; else e.ppq = (double) e.label * bpm / (60.0 * sr);
        }
    freeLabel = e.label + n; e.spb = sr * 60.0 / bpm; e.bypass = hostBypass;
    curBpm = bpm; playing = e.playing; if (e.playing) ppqOrigin = e.ppq - (double) e.label / e.spb;
    const float mi = b.getMagnitude (0, n); meterIn = std::max (mi, meterIn.load() * 0.9f);

    auto& L = shared(); const int r = role.load();
    for (int o = 0; o < n; o += kChunk)
    {
        const int m = std::min (kChunk, n - o); float* io[2] = { b.getWritePointer (0, o), nch > 1 ? b.getWritePointer (1, o) : nullptr };
        EnvCtx c = e; c.label += o; c.ppq += o / e.spb;
        if (r == 0) runMaster (io, nch, m, c, L); else runSlave (io, nch, m, c, L, r - 1);
    }
    const float mo = b.getMagnitude (0, n); meterOut = std::max (mo, meterOut.load() * 0.9f);
}
void PsyPhaseProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) { run (b, false); }
void PsyPhaseProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) { run (b, true); }

//============================================================================== giro lento (20 Hz, thread messaggi)
void PsyPhaseProcessor::tick()
{
    auto& L = shared();
    if (isMaster())
    {
        if (L.master.load() == id)
        {
            if (L.masterReady != id)
            {
                // master nuovo accanto a slave gia' regolati: parte dai loro valori
                if (! stateRestored) for (int i = 0; i < NLANES; ++i) if (L.lane[(size_t) i].count > 0 && L.lane[(size_t) i].fromSlave) pushOwnLane (i, readVals (L.lane[(size_t) i]));
                publish (L); L.masterReady = id;
            }
            publish (L);
        }
        pollAuto();
    }
    else
    {
        const bool now = L.hasMaster();
        if (hadMaster && ! now) pushOwnLane (role.load() - 1, readVals (L.lane[(size_t) role.load() - 1]));   // master tolto: tieni i suoi valori
        hadMaster = now;
    }
}

//============================================================================== AUTO
void PsyPhaseProcessor::startAuto()
{
    if (! isMaster() || state == AutoState::thinking) return;
    shared().epoch++; state = AutoState::waitPlay; progress = 0; lastHead = shared().group.headPos; lastLen = 0;
    lastMove = lastGrow = juce::Time::getMillisecondCounter();
}
void PsyPhaseProcessor::cancelAuto() { if (state != AutoState::thinking) { state = AutoState::idle; progress = 0; } }

void PsyPhaseProcessor::pollAuto()
{
    auto& L = shared(); const auto now = juce::Time::getMillisecondCounter();
    if (state == AutoState::waitPlay || state == AutoState::listening)
    {
        const int ep = L.epoch.load(); const auto head = L.group.headPos.load();
        if (head != lastHead) { lastHead = head; lastMove = now; }
        const double bpm = curBpm.load(), spb = sr * 60.0 / std::max (30.0, bpm);
        if (now - lastMove > 700 || L.group.epochDone.load() != ep) { state = AutoState::waitPlay; progress = 0; return; }
        state = AutoState::listening;
        const bool linked = hasSlaves(); int64_t s = L.group.vs, e = L.group.ve; std::array<bool, NLANES> has {};
        const int64_t groupLen = e - s;
        if (linked)
            for (int i = 0; i < NLANES; ++i)
            {
                auto& t = L.lane[(size_t) i]; if (t.count == 0) continue;
                if (t.pre.epochDone.load() != ep || t.post.epochDone.load() != ep) { if (groupLen < (int64_t) (4 * spb)) { progress = 0; return; } continue; }   // slave muto: si va avanti senza
                has[(size_t) i] = true; s = std::max ({ s, t.pre.vs.load(), t.post.vs.load() }); e = std::min ({ e, t.pre.ve.load(), t.post.ve.load() });
            }
        const int64_t len = std::max<int64_t> (0, e - s), want = std::min ((int64_t) (8 * spb + 0.35 * sr), kRing - 65536 - 8192);
        if (len > lastLen + 64) { lastLen = len; lastGrow = now; }
        progress = (float) juce::jlimit (0.0, 1.0, (double) len / (double) want);
        const bool loopDone = now - lastGrow > 900 && len >= (int64_t) (3.7 * spb);      // loop corto: basta un giro completo
        if (now - lastGrow > 6000 && len < (int64_t) (3.7 * spb))
        {
            lastResult = {}; lastResult.notes = { "Il loop e' troppo corto o l'audio si interrompe: serve almeno una battuta." }; haveResult = true; ++resultSerial; state = AutoState::failed; return;
        }
        if (len < want && ! loopDone) return;

        AnaInput in; in.sr = sr; in.bpm = bpm; in.n = (int) std::min (len, want); in.linked = linked; const int64_t a = e - in.n;
        in.ppq0 = ppqOrigin.load() + (double) a / spb; in.group.resize ((size_t) in.n); L.group.read (a, in.n, in.group.data());
        for (int i = 0; i < NLANES; ++i)
        {
            in.cur[(size_t) i] = ownVals (i); in.pdc[(size_t) i] = pdc[(size_t) i] * 0.001 * sr; in.has[(size_t) i] = has[(size_t) i];
            if (! has[(size_t) i]) continue;
            in.pre[(size_t) i].resize ((size_t) in.n); in.post[(size_t) i].resize ((size_t) in.n);
            L.lane[(size_t) i].pre.read (a, in.n, in.pre[(size_t) i].data()); L.lane[(size_t) i].post.read (a, in.n, in.post[(size_t) i].data());
            float m = 0; for (float x : in.pre[(size_t) i]) m = std::max (m, std::abs (x)); if (m < 1.0e-4f) in.has[(size_t) i] = false;
        }
        in.phi = (phi.load() + groupValue (gGrid)) * 0.001 * sr; in.targetDb = groupValue (gTarget); in.splitPct = groupValue (gSplit);
        in.doPhase = groupValue (gDoPhase) > 0.5f; in.doLevel = groupValue (gDoLevel) > 0.5f; in.doTail = groupValue (gDoTail) > 0.5f;
        state = AutoState::thinking; worker = std::make_unique<Worker> (std::move (in)); worker->startThread();
    }
    else if (state == AutoState::thinking && worker != nullptr && worker->ready)
    {
        worker->waitForThreadToExit (2000); const AnaResult r = worker->out; worker.reset();
        lastResult = r; haveResult = true; ++resultSerial;
        if (r.ok) { applyResult (r); state = AutoState::done; } else state = AutoState::failed;
    }
}

void PsyPhaseProcessor::applyResult (const AnaResult& r)
{
    for (int i = 0; i < NLANES; ++i) { undoVals[(size_t) i] = ownVals (i); undoPdc[(size_t) i] = pdc[(size_t) i]; } undoPhi = phi; undoValid = true;
    phi = (float) (r.phi * 1000.0 / sr) - groupValue (gGrid);
    for (int i = 0; i < NLANES; ++i) { pdc[(size_t) i] = (float) (r.pdc[(size_t) i] * 1000.0 / sr); fader[(size_t) i] = (float) r.fader[(size_t) i]; }
    if (groupValue (gCompare) > 0.5f) { setGroupParam (gCompare, 0, 1); setGroupParam (gCompare, 0, 0); setGroupParam (gCompare, 0, 2); }
    for (int i = 0; i < NLANES; ++i) pushOwnLane (i, r.val[(size_t) i]);
    publish (shared());
}
void PsyPhaseProcessor::undoAuto()
{
    if (! undoValid || ! isMaster()) return;
    for (int i = 0; i < NLANES; ++i) { pushOwnLane (i, undoVals[(size_t) i]); pdc[(size_t) i] = undoPdc[(size_t) i]; } phi = undoPhi; undoValid = false; haveResult = false; state = AutoState::idle; publish (shared());
}

//============================================================================== stato
void PsyPhaseProcessor::getStateInformation (juce::MemoryBlock& mb)
{
    auto t = apvts.copyState(); const int r = role.load();
    t.setProperty ("role", r, nullptr); t.setProperty ("link", link.load(), nullptr);
    t.setProperty ("phi", phi.load(), nullptr); 
    for (int i = 0; i < NLANES; ++i) { t.setProperty ("pdc" + juce::String (i), pdc[(size_t) i].load(), nullptr); t.setProperty ("fader" + juce::String (i), fader[(size_t) i], nullptr); }
    if (r > 0 && linkedToMaster())                                             // lo slave salva i valori decisi dal master
        for (int p = 0; p < NLP; ++p)
        {
            auto c = t.getChildWithProperty ("id", juce::String (lanePrefix[r - 1]) + laneDefs[(size_t) p].id);
            if (c.isValid()) c.setProperty ("value", shared().lane[(size_t) r - 1].vals[(size_t) p].load(), nullptr);
        }
    if (auto x = t.createXml()) copyXmlToBinary (*x, mb);
}
void PsyPhaseProcessor::setStateInformation (const void* d, int n)
{
    auto x = getXmlFromBinary (d, n); if (x == nullptr || ! x->hasTagName (apvts.state.getType())) return;
    auto t = juce::ValueTree::fromXml (*x); apvts.replaceState (t); stateRestored = true;
    phi = (float) t.getProperty ("phi", 0.0);
    for (int i = 0; i < NLANES; ++i) { pdc[(size_t) i] = (float) t.getProperty ("pdc" + juce::String (i), 0.0); fader[(size_t) i] = (float) t.getProperty ("fader" + juce::String (i), 1.0); }
    if (isMaster() && shared().masterReady == id) shared().masterReady = 0;
    role = juce::jlimit (0, 3, (int) t.getProperty ("role", 0)); link = juce::jlimit (0, Hub::NLINKS - 1, (int) t.getProperty ("link", 0)); hub->changed();
}

juce::AudioProcessorEditor* PsyPhaseProcessor::createEditor() { return new PsyPhaseEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PsyPhaseProcessor(); }

// PsyPhase - collegamento fra le istanze (master e slave) nello stesso processo di Cubase
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Dsp.h"

namespace psy
{
constexpr int kRingBits = 19;
constexpr int64_t kRing = (int64_t) 1 << kRingBits, kRingMask = kRing - 1;

// Registratore circolare indicizzato con la posizione di progetto (label).
// Un solo thread scrive (audio), gli altri leggono.
class TapBuffer
{
public:
    void allocate()
    {
        if (data != nullptr) return;
        data.reset (new std::atomic<float>[(size_t) kRing]);
        for (int64_t i = 0; i < kRing; ++i) data[(size_t) i].store (0, std::memory_order_relaxed);
        ok.store (true, std::memory_order_release);
    }
    bool ready() const { return ok.load (std::memory_order_acquire); }

    void write (int64_t label, const float* x, int n, int epoch)
    {
        if (! ready()) return;
        for (int i = 0; i < n; ++i) data[(size_t) ((label + i) & kRingMask)].store (x[i], std::memory_order_relaxed);

        if (epoch != myEpoch) { myEpoch = epoch; have = false; run = false; }
        const int64_t a = label, b = label + n;
        if (run && a == re) re = b; else { rs = a; re = b; run = true; }
        if (! have) { ms = rs; me = re; have = true; }
        else if (rs <= me && re >= ms) { ms = std::min (ms, rs); me = std::max (me, re); rs = ms; }   // si toccano (anche dopo un giro di loop)
        else if (std::max (me, re) - std::min (ms, rs) > kRing || re - rs > me - ms) { ms = rs; me = re; }
        if (me - ms > kRing - 65536) ms = me - (kRing - 65536);
        // dopo un salto indietro del loop la testina riparte dentro l'intervallo: "re" resta la testina reale
        re = b;
        vs.store (ms, std::memory_order_relaxed); ve.store (me, std::memory_order_relaxed);
        headPos.store (b, std::memory_order_release);
        epochDone.store (epoch, std::memory_order_release);
    }
    float at (int64_t label) const { return ! ready() ? 0.0f : data[(size_t) (label & kRingMask)].load (std::memory_order_relaxed); }
    void read (int64_t label, int n, float* out) const { for (int i = 0; i < n; ++i) out[i] = at (label + i); }

    std::atomic<int64_t> vs { 0 }, ve { 0 }, headPos { INT64_MIN / 2 };
    std::atomic<int> epochDone { -1 };
private:
    std::unique_ptr<std::atomic<float>[]> data; std::atomic<bool> ok { false };
    int64_t rs = 0, re = 0, ms = 0, me = 0; bool have = false, run = false; int myEpoch = -1;
};

struct OnsetRing
{
    static constexpr int N = 64;
    std::array<std::atomic<int64_t>, N> t {};
    std::atomic<uint32_t> count { 0 };
    std::atomic<uint32_t> validFrom { 0 };
    void jump() { validFrom.store (count.load (std::memory_order_relaxed), std::memory_order_relaxed); }   // salto del trasporto: gli attacchi vecchi non valgono piu'
    void push (int64_t label) { const auto c = count.load (std::memory_order_relaxed); t[c % N].store (label, std::memory_order_relaxed); count.store (c + 1, std::memory_order_release); }
    // copia in ordine crescente gli attacchi dentro [from, to]
    int collect (int64_t from, int64_t to, int64_t shift, int64_t* out, int maxOut) const
    {
        const auto c = count.load (std::memory_order_acquire); int n = 0;
        for (uint32_t k = std::max (validFrom.load (std::memory_order_relaxed), c > (uint32_t) N - 4 ? c - ((uint32_t) N - 4) : 0u); k < c; ++k)
        {
            const auto v = t[k % N].load (std::memory_order_relaxed) + shift;
            if (v >= from && v <= to && n < maxOut) out[n++] = v;
        }
        std::sort (out, out + n);
        return n;
    }
};

struct LaneShared
{
    TapBuffer pre, post;                         // prima e dopo le correzioni
    std::atomic<uint32_t> owner { 0 };           // istanza slave proprietaria
    std::atomic<int> count { 0 };                // quante istanze dichiarano questo ruolo
    std::array<std::atomic<float>, NLP> vals {}; // valori in vigore
    std::atomic<bool> fromSlave { false };       // scritti da uno slave rimasto senza master
    std::atomic<float> peak { 0 };
    OnsetRing onsets;
};

struct LinkShared
{
    std::array<LaneShared, NLANES> lane;
    TapBuffer group;                             // ingresso del master
    std::atomic<uint32_t> master { 0 }, masterReady { 0 };   // "ready" = i suoi valori sono quelli validi
    bool hasMaster() const { const auto m = master.load(); return m != 0 && masterReady.load() == m; }
    std::atomic<int> masterCount { 0 };
    std::atomic<int> trig { 0 };                 // 0 = 1/4, 1 = 1/8, 2 = audio cassa
    std::atomic<bool> compare { false };
    std::atomic<float> gridMs { 0 };             // correzione manuale della griglia
    std::atomic<float> phi { 0 };                // attacco cassa misurato, nel tempo della cassa (campioni)
    std::array<std::atomic<float>, NLANES> pdc {}; // ritardo di ogni corsia verso il gruppo (campioni)
    std::atomic<int> epoch { 0 };
    std::atomic<int> lateKick { 0 };             // blocchi in cui l'audio della cassa e' arrivato tardi
    bool allocated = false;
    void allocate()
    {
        if (allocated) return;
        for (auto& l : lane) { l.pre.allocate(); l.post.allocate(); }
        group.allocate(); allocated = true;
    }
};

struct HubMember
{
    virtual ~HubMember() = default;
    virtual uint32_t hubId() const = 0;
    virtual int hubLink() const = 0;
    virtual int hubRole() const = 0;             // 0 master, 1..3 = corsia + 1
    virtual void setLaneParamFromUi (int lane, int param, float value, int gesture) = 0;  // gesture: 1 inizio, 0 valore, 2 fine
};

class Hub
{
public:
    static constexpr int NLINKS = 4;
    std::array<LinkShared, NLINKS> links;

    uint32_t newId() { return ++ids; }
    void add (HubMember* m)    { const juce::ScopedLock sl (lock); members.addIfNotAlreadyThere (m); refresh(); }
    void remove (HubMember* m) { const juce::ScopedLock sl (lock); members.removeFirstMatchingValue (m); refresh(); }
    void changed()             { const juce::ScopedLock sl (lock); refresh(); }

    template <typename Fn> bool withMaster (int link, Fn&& fn)
    {
        const juce::ScopedLock sl (lock);
        const auto id = links[(size_t) link].master.load();
        for (auto* m : members) if (m->hubId() == id && id != 0) { fn (*m); return true; }
        return false;
    }
    bool roleTaken (int link, int role, uint32_t except)
    {
        const juce::ScopedLock sl (lock);
        for (auto* m : members) if (m->hubId() != except && m->hubLink() == link && m->hubRole() == role) return true;
        return false;
    }

private:
    void refresh()
    {
        for (int k = 0; k < NLINKS; ++k)
        {
            auto& L = links[(size_t) k];
            uint32_t own[4] {}; int cnt[4] {};
            for (auto* m : members)
                if (m->hubLink() == k) { const int r = m->hubRole(); if (cnt[r]++ == 0) own[r] = m->hubId(); }
            if (cnt[0] + cnt[1] + cnt[2] + cnt[3] > 0) L.allocate();
            for (int i = 0; i < NLANES; ++i) { L.lane[(size_t) i].owner = own[i + 1]; L.lane[(size_t) i].count = cnt[i + 1]; }
            L.masterCount = cnt[0]; L.master = own[0];
        }
    }
    juce::CriticalSection lock;
    juce::Array<HubMember*> members;
    std::atomic<uint32_t> ids { 0 };
};
} // namespace psy

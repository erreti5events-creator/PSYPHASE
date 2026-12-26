// PsyPhase - AUTO: ascolta cassa, basso e sub, misura, calcola le correzioni e le verifica (C++ puro)
#pragma once
#include <string>
#include "Dsp.h"

namespace psy
{
struct Metrics
{
    double corr = 1.0;       // -1..+1 sulla fondamentale, dove le corsie si sovrappongono (+1 = in fase)
    double cancelDb = 0.0;   // perdita peggiore per cancellazione (dB, <= 0)
    double volErrDb = 0.0;   // scarto massimo dei livelli dal bilanciamento richiesto
    double overlap = 0.0;    // frazione di tempo in cui almeno due corsie si sovrappongono
    bool   valid = false;
    double fit() const { return valid ? 100.0 * (0.6 * 0.5 * (1.0 + corr) + 0.4 * std::max (0.0, 1.0 - volErrDb / 8.0)) : 0.0; }
};

struct AnaInput
{
    double sr = 48000, bpm = 200, ppq0 = 0;             // ppq0 = quarti al campione 0
    int n = 0;
    bool linked = true;                                 // true: slave; false: solo gruppo
    std::array<bool, NLANES> has {};
    std::array<std::vector<float>, NLANES> pre, post;   // linked
    std::vector<float> group;
    std::array<LaneVals, NLANES> cur;
    double phi = 0, targetDb = -2.0, splitPct = 100.0;
    std::array<double, NLANES> pdc {};
    bool doPhase = true, doLevel = true, doTail = true;
};

struct AnaResult
{
    bool ok = false;
    std::array<LaneVals, NLANES> val;
    double phi = 0; std::array<double, NLANES> pdc {}, fader { 1, 1, 1 };
    double match = 1.0;                                 // quanto il gruppo corrisponde alla somma degli slave
    Metrics before, after;
    std::array<double, NLANES> freq {}, coher { 1, 1, 1 };
    std::vector<std::string> notes;
};

AnaResult analyse (const AnaInput&);

// Misura usata anche dall'interfaccia. Corsie gia' allineate nel tempo e ridotte con lowBand
// (tutto alla frequenza sr / lowDecim); origins = campioni in cui parte la cassa.
Metrics measureLow (const std::array<const std::vector<double>*, NLANES>& low, double rate, double spbLow,
                    const std::vector<double>& originsLow, double targetDb, double f0);

// Banda grave (25-180 Hz) a fase zero, decimata di D
int  lowDecim (double sr);
std::vector<double> lowBand (const std::vector<float>& x, double sr);
std::string noteName (double hz);
} // namespace psy

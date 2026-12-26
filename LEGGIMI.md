# PsyPhase 0.1

VST3 per Cubase su Mac. Mette in fase e bilancia cassa, basso e sub, fino a 240 BPM.
È un effetto (insert), non uno strumento: in Cubase lo trovi fra gli effetti.

## Compilare con GitHub

1. Crea un repository nuovo, per esempio `PsyPhase`. Meglio uno nuovo: nella radice ci sta un solo `CMakeLists.txt`, quindi un solo plugin.
2. Trascina nella radice tutti i file di questa cartella.
3. La cartella `.github` di solito non si carica, perché il Mac la nasconde. Creala a mano:
   **Add file > Create new file**, scrivi come nome `.github/workflows/psyphase.yml`
   e incolla il contenuto del file `psyphase.yml`. Poi **Commit changes**.
4. Apri **Actions**, aspetta il segno verde e scarica **PsyPhase-mac**.

## Installare

Copia `PsyPhase.vst3` in `/Library/Audio/Plug-Ins/VST3`, poi nel Terminale:

    sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/PsyPhase.vst3

Riavvia Cubase.

## Usarlo

1. Metti PsyPhase sul **gruppo** cassa e basso, come **primo** insert.
2. Mettilo sulle tracce **cassa**, **basso** e **sub**, come **ultimo** insert.
   Il ruolo lo sceglie dal nome della traccia; se sbaglia, cambialo in alto.
3. Apri quello sul gruppo, premi Play e poi **AUTO ALLINEA**. Ascolta due battute e imposta tutto.
4. Con **PRIMA / DOPO** senti la differenza. **ANNULLA** torna ai valori precedenti.

Se il sub è dentro lo stesso synth del basso, bastano cassa e basso.
Più gruppi nello stesso progetto: usa una lettera **LINK** diversa per ognuno.

## Cosa fa AUTO

- **Fase**: polarità, ritardo e rotazione di sub e basso, prima tra loro e poi con la coda della cassa. La cassa non viene spostata.
- **Volumi**: pareggia i quattro sedicesimi e porta il basso al livello scelto con **BASSO** (di serie 2 dB sotto la cassa, misurato sulle basse). Fra cassa e basso abbassa sempre quello più forte, al massimo di 6 dB.
- **Coda**: chiude la coda della cassa dove entra il basso e toglie il basso che suona sotto la cassa.

I tre pulsanti **AUTO CORREGGE** decidono cosa può toccare.

## Comandi per traccia

| Comando | Cosa fa |
|---|---|
| FASE / FASE A | Rotazione da 0 a 360 gradi, esatta alla frequenza scelta |
| Ø 180 | Inverte la polarità |
| RITARDO | Sposta la traccia di ±12 ms |
| VOLUME | Livello dopo le correzioni |
| CODA (cassa), DUCK (basso, sub) | Quanto chiudere, fino a dove, con che sfumatura |
| LOW CUT, HIGH CUT | Filtri a 24 dB per ottava |
| BASSE / BASSE A | Alza o abbassa le basse intorno a una frequenza |
| 4 PASSI | Volume di ogni sedicesimo |

Shift = movimento fine. Doppio clic = valore iniziale. Tasto destro = scrivi il numero.
Nell'oscilloscopio le linee CODA e DUCK si trascinano.

## Comandi del gruppo

- **TRIGGER**: da dove partono coda e duck. `1/4` e `1/8` seguono la griglia; `CASSA` segue l'attacco vero della cassa, utile nei break.
- **GRIGLIA**: sposta il trigger se la cassa non cade sul quarto.
- **CONFINE**: solo senza slave, dove finisce la zona cassa.
- **TETTO SUB**: limita la banda grave. **MONO**: mono sotto la frequenza scelta. **CLIP**, **USCITA**.

## Leggere le misure

- **Fase**: da -1 (si cancellano) a +1 (in fase), sulla fondamentale.
- **Cancellazione**: il punto peggiore, in dB. Zero è l'obiettivo.
- **Scarto volumi**: distanza massima dal bilanciamento richiesto.
- **Numero grande**: 60% fase, 40% volumi.
- **Striscia** sotto le onde: chiara dove si rinforzano, rossa dove si cancellano, spenta dove suona una traccia sola.

## Limiti

- Senza slave PsyPhase vede solo la somma: può correggere volumi e giunzione, non la fase fra tracce già mescolate.
- Se l'oscillatore del synth è libero, la fase cambia a ogni nota. PsyPhase lo segnala: attiva retrigger o phase reset nel synth.
- Se cassa e basso hanno note diverse, l'allineamento vale solo intorno alla giunzione. Intona la cassa.
- Ogni istanza aggiunge 12 ms di latenza, che Cubase compensa. Per suonare dal vivo mettilo dopo la registrazione.

Font Chakra Petch, licenza OFL (vedi OFL.txt). Costruito con JUCE 8.0.15.

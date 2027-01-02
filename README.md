# Quantaudio

Quantizzatore audio standalone scritto in C++17 con JUCE 8.

## Compilare
**Windows:** installa Visual Studio 2022 (C++ desktop), CMake e Git, poi esegui `build_windows.bat`.
La prima volta scarica JUCE. L'output è `Quantaudio.exe` nella cartella `build-ninja\Quantaudio_artefacts\Release\Standalone`.

**Senza compilatore:** carica il progetto su un repository GitHub: l'azione `build` produce
i binari Windows scaricabili dalla scheda *Actions*.

**macOS / Linux:** `cmake -S . -B build && cmake --build build --config Release`

## Uso
1. Carica un file audio (WAV, AIFF, FLAC) tramite il pulsante **Carica file** o trascinandolo nella finestra.
2. Premi **Analizza**: il motore rileva gli onset e calcola i punti di aggancio (snap point).
3. Modifica manualmente gli snap point nella timeline (triangoli sulla corsia Originale).
4. Premi **Quantizza**: il motore porta i punti sulla griglia, segmenta l'audio e renderizza.
5. Regola griglia, intensità, sensibilità e giunzioni; correggi i segmenti trascinandoli.
6. Ascolta il risultato con **Anteprima** (interruttore **Ascolta quantizzato** per l'A/B).
7. Esporta il file quantizzato con **Esporta WAV** o trascinalo nel progetto (handle in alto a destra).

### Linea del tempo
- **Rotellina** = zoom sulla posizione del cursore
- **Trascinamento** = scorrimento della vista
- **Scrollbar** orizzontali sotto ogni corsia per navigare
- **Pulsanti + / −** in alto a destra di ogni corsia per lo zoom
- **Doppio clic** sulla corsia **Originale** = aggiunge o rimuove uno snap point
- Fili gialli = colpo in anticipo; rosa = in ritardo
- Trascina uno snap point o la linea di un segmento per spostarlo manualmente
- La modifica manuale dei punti si perde se cambi la sensibilità

## Come funziona
1. **Onset detection SuperFlux** (Böck e Widmer, 2013), normalizzata per bande, con soglia
   adattiva; ogni punto viene poi portato sull'inizio fisico del transiente.
2. **Tempo:** autocorrelazione dell'inviluppo, affinata con la coerenza di fase dei punti.
3. **Quantizzazione:** ogni punto va verso la linea di griglia più vicina (intensità 0-100%).
   Se due punti cadono sulla stessa linea comanda il più forte.
4. **Segmenti:** da uno snap point al successivo, con 8 ms di margine per salvare l'attacco.
5. **Giunzioni**
   - *Taglia e sposta*: sovrapposizioni con fade-out/fade-in; vuoti riempiti con un mix
     (in dissolvenza) del materiale attorno al taglio, riflesso senza ripetere l'attacco.
   - *Elastico*: WSOLA allunga o accorcia il corpo di ogni segmento, lasciando intatto l'attacco.
     Niente vuoti; adatto a note tenute, voce e basso.

## Limiti di questa versione (0.1)
- Tempo costante; il BPM stimato può sbagliare (es. 2/3 o doppio) con esecuzioni molto imprecise
  o materiale poco ritmico: in quel caso impostalo a mano.
- Un colpo sbagliato di oltre mezzo passo di griglia va sulla linea sbagliata: usa 1/8 o 1/4.
- Massimo 5 minuti, mono o stereo, una traccia per volta (nessuna quantizzazione di gruppo
  multimicrofono). Export a 24 bit.
- Quando trascini il file quantizzato in una DAW, allinealo manualmente alla traccia di riferimento
  (click track) — il file inizia al campione 0 ma la griglia potrebbe non coincidere con l'inizio
  del file.

## Sviluppi possibili
Beat tracking a tempo variabile (programmazione dinamica di Ellis, o reti neurali),
time-stretch Rubber Band, gruppi multitraccia, padding di allineamento export per
trascinamento perfetto nella DAW.

## Licenza
JUCE è AGPLv3 oppure commerciale: per distribuire a codice chiuso serve la licenza JUCE.

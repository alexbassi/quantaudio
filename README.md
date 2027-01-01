# Quantaudio

Quantizzatore audio (VST3 + applicazione standalone) scritto in C++17 con JUCE 8.

## Compilare
**Windows:** installa Visual Studio 2022 (C++ desktop), CMake e Git, poi esegui `build_windows.bat`.
La prima volta scarica JUCE. Copia `Quantaudio.vst3` in `C:\Program Files\Common Files\VST3`.

**Senza compilatore:** carica il progetto su un repository GitHub: l'azione `build` produce
i binari Windows scaricabili dalla scheda *Actions*.

**macOS / Linux:** `cmake -S . -B build && cmake --build build --config Release`

## Uso
### Cubase
1. Inserisci Quantaudio come insert sulla traccia.
2. Premi **Analizza** e avvia la riproduzione: il plugin accumula l'audio della DAW
   (i buffer passano inalterati) per tutta la riproduzione o la selezione; fermala.
   A fine acquisizione parte l'analisi di onset e snap point.
3. Sistemati gli snap point nella timeline, poi premi **Quantizza**.
4. Regola griglia, intensità, sensibilità e giunzioni; correggi i segmenti trascinandoli.
   In riproduzione senti la versione quantizzata (interruttore **Ascolta quantizzato** per l'A/B).
5. Premi **Applica**: da quel momento il plugin sostituisce l'audio in ingresso con quello
   quantizzato, allineato alla posizione della traccia. Per stamparlo in modo definitivo
   usa la funzione di bounce/export della DAW.
   In alternativa **Trascina nel progetto** o **Esporta WAV**.

Nella timeline puoi trascinare gli snap point (triangoli sulla corsia Originale) e le linee
di giunzione dei segmenti (corsia Quantizzata) per correggere manualmente il risultato.

L'audio registrato non viene salvato nel progetto: esporta prima di chiudere.

### Audacity
Audacity non fornisce in modo affidabile posizione e tempo ai plugin, quindi:
esporta la traccia in WAV, apri Quantaudio (menu Effetti, o lo standalone), carica il file
o trascinalo nella finestra, **Analizza**, sistema gli snap point, **Quantizza**,
**Esporta WAV** e reimporta.
Non premere "Applica" sull'effetto: il lavoro passa dal file.

### Linea del tempo
Rotellina = zoom, trascinamento = scorrimento, doppio clic sulla corsia **Originale** =
aggiunge o rimuove uno snap point. Fili gialli: colpo in anticipo; rosa: in ritardo.
Trascina uno snap point o la linea di un segmento per spostarlo manualmente.
La modifica manuale dei punti si perde se cambi la sensibilità.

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

## Stato dell'implementazione VST3 (congelata)

**Lo sviluppo del plugin VST3 è congelato**: le API VST3 standard non offrono
l'accesso alle informazioni che servirebbero per un workflow di editing vero e proprio,
e il supporto ARA 2 non è al momento verificabile. Lo sviluppo si concentra sulla
**versione standalone**, che offre lo stesso workflow completo su file audio.

Le limitazioni note del plugin VST3 (resta nel codice solo a scopo di riferimento):

- **Nessuna selezione/accesso alla traccia**: il plugin riceve solo i buffer audio che la
  DAW gli passa in `processBlock`. Non può sapere quale porzione della traccia è
  selezionata, né accedere a clip ed eventi. Ciò che arriva è ciò che viene elaborato.
- **Nessun controllo del trasporto**: il plugin non può avviare o fermare la riproduzione
  della DAW. **Analizza** arma l'acquisizione e l'audio viene registrato quando la DAW
  lo fa passare (playback oppure render offline su selezione).
- **Applica dipendente dall'host**: la sostituzione dell'audio in ingresso con quello
  quantizzato richiede che la DAW riporti la posizione in campioni (playhead) e che il
  rendering avvenga a frequenza di campionamento uguale a quella host. In render offline
  il risultato va verificato con un bounce di prova.
- **Stato non persistente**: la sessione audio (audio acquisito, snap point, segmenti)
  non viene salvata nel progetto: solo i parametri APVTS sopravvivono al reload.

## Limiti di questa versione (0.1)
- Tempo costante; il BPM stimato può sbagliare (es. 2/3 o doppio) con esecuzioni molto imprecise
  o materiale poco ritmico: in quel caso impostalo a mano.
- Un colpo sbagliato di oltre mezzo passo di griglia va sulla linea sbagliata: usa 1/8 o 1/4.
- Massimo 5 minuti, mono o stereo, una traccia per volta (nessuna quantizzazione di gruppo
  multimicrofono). Export a 24 bit.

## Sviluppi possibili
**ARA 2** — se un domani si vorrà riattivare il plugin in Cubase Pro: accesso a
selezioni, clip ed eventi audio, posing preciso degli snap point sugli eventi,
scrittura del risultato direttamente sulla traccia. Da validare su una versione di
Cubase con supporto ARA.
Poi: beat tracking a tempo variabile (programmazione dinamica di Ellis, o reti neurali),
time-stretch Rubber Band, gruppi multitraccia.

## Licenza
JUCE è AGPLv3 oppure commerciale: per distribuire il plugin a codice chiuso serve la licenza JUCE.

# Quantaudio

Quantizzatore audio standalone scritto in C++17 con JUCE 8.

## Compilare
**Windows:** installa Visual Studio 2022 (C++ desktop), CMake e Git, poi esegui `build_windows.bat`.
La prima volta scarica JUCE. L'output è `Quantaudio.exe` nella cartella `build-ninja\Quantaudio_artefacts\Release\Standalone`.

**macOS / Linux:** `cmake -S . -B build && cmake --build build --config Release`

## Windows 64 bits - Download eseguibile
Puoi scaricare l'eseguibile precompilato (nessun compilatore richiesto) dalla sezione **Actions** di GitHub:
1. Vai su [GitHub Actions](https://github.com/alexbassi/quantaudio/actions)
2. Seleziona l'ultima run completata del workflow `build`
3. Scarica l'artefatto `Quantaudio-Windows-x64.zip` dalla sezione "Artifacts"
4. Estrai lo zip e avvia `Quantaudio.exe`

Nota: il download richiede che il workflow GitHub Actions sia configurato nel repository. Se non è disponibile, compila da sorgente seguendo le istruzioni sopra.

## Uso

![Interfaccia Quantaudio](docs/guida_interfaccia.png)

### Flusso di lavoro tipico

1. **Carica il file audio**
   - Clicca **Carica file** o trascina un file WAV/AIFF/FLAC nella finestra
   - La timeline mostra la forma d'onda nella corsia **Originale**

2. **Analizza** (classico o AI)
   - **Analizza classica**: usa l'algoritmo SuperFlux per onset detection e autocorrelazione per BPM
   - **Analizza AI** (solo standalone): usa Madmom (deep learning) per beat tracking più preciso
     - Richiede `mmw.exe` nella stessa cartella di `Quantaudio.exe`
     - Build di `mmw.exe`: vedi `ai/README.md`
     - Se `mmw.exe` non è presente, il pulsante mostra un errore
   - Il motore rileva gli onset e calcola i **snap point**
   - I snap point appaiono come triangoli gialli sulla corsia Originale
   - Il BPM viene stimato automaticamente (puoi correggerlo con la manopola **Tempo**)
   - Se il BPM è errato, clicca **Deduci BPM dalla traccia** per una nuova stima

3. **Modifica gli snap point (opzionale)**
   - Trascina i triangoli gialli per correggere la posizione degli onset
   - Doppio clic sulla corsia Originale per aggiungere/rimuovere snap point
   - Usa **Sposta griglia ms** per shiftare l'intera griglia in avanti o indietro
   - Questo passaggio è utile se l'automatico ha perso qualche colpo

4. **Quantizza**
   - Premi **Quantizza**: il motore porta i snap point sulla griglia e renderizza l'audio
   - La corsia **Quantizzata** mostra il risultato allineato
   - I fili gialli (anticipo) e rosa (ritardo) mostrano gli spostamenti effettuati

5. **Regola i parametri**
   - **Intensità %**: quanto obbedire alla griglia (100% = allineamento perfetto, valori minori = più naturale)
   - **Sensibilità %**: quanti onset rilevare (valori alti = più punti, possibili falsi positivi)
   - **Griglia**: risoluzione della griglia (1/4, 1/8, 1/16, triplette)
   - **Giunzioni**: *Taglia e sposta* (taglia e riattacca) o *Elastico* (time-stretch WSOLA)
   - **Riempi i vuoti**: se attivo, i gap tra segmenti vengono riempiti con materiale riflesso
   - **Crossfade ms**: durata dei fade nelle sovrapposizioni

6. **Modifica i segmenti (opzionale)**
   - Dopo la quantizzazione, trascina le linee verticali sulla corsia Quantizzata per spostare i segmenti
   - I segmenti vicini non si spostano; le giunzioni vengono ri-processate automaticamente

7. **Ascolta e valuta**
   - Clicca **Anteprima** per ascoltare il risultato
   - Usa **Ascolta quantizzato** per alternare tra originale e quantizzato (A/B)
   - La linea verticale durante l'anteprima mostra la posizione di riproduzione

8. **Esporta**
   - **Esporta WAV**: salva il file quantizzato su disco
   - **Trascina nel progetto** (handle in alto a destra): crea un file temporaneo e lo trascina nella DAW
   - Nota: quando trascini nella DAW, allinea manualmente il file alla traccia di riferimento (click track)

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

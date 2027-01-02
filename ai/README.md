# mmw.exe - Audio Analysis Wrapper

Eseguibile standalone che usa Librosa per l'analisi audio (beat tracking e onset detection).

## Requisiti
- Python 3.8+ (Librosa supporta versioni più recenti)
- py launcher (installato con Python)

## Build
1. Installa le dipendenze:
   ```
   py -m pip install -r requirements.txt
   ```

2. Installa PyInstaller:
   ```
   py -m pip install pyinstaller
   ```

3. Compila l'eseguibile:
   ```
   py -m PyInstaller --onefile --name mmw analyze.py
   ```

L'output è `dist\mmw.exe`. Copialo nella stessa cartella di `Quantaudio.exe`.

## Uso
```
mmw.exe input.wav output.json [--min-bpm 60] [--max-bpm 200]
```

## Output JSON
```json
{
  "bpm": 120.0,
  "sample_rate": 44100.0,
  "duration": 3.5,
  "snap_points": [
    {"sample": 1024, "strength": 1.0},
    {"sample": 22050, "strength": 1.0}
  ],
  "beat_positions": [0.0, 0.5, 1.0]
}
```

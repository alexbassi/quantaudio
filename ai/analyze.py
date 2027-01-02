#!/usr/bin/env python3
"""
Audio analysis wrapper for Quantaudio using Librosa.
Generates snap points and BPM estimation from audio file.

Usage:
    python analyze.py input.wav output.json [--min-bpm 60] [--max-bpm 200]
"""

import sys
import json
import argparse
import numpy as np
import librosa
import librosa.beat


def analyze_audio(audio_path, min_bpm=60, max_bpm=200):
    """
    Analyze audio file using Librosa to extract:
    - BPM estimate
    - Onset times (snap points)
    - Beat positions (optional, for reference)
    """
    try:
        # Load audio
        y, sr = librosa.load(audio_path, sr=None, mono=True)
        if y is None or len(y) == 0:
            raise ValueError("Could not load audio file")

        duration = len(y) / sr

        # Onset detection using Librosa (multiple methods combined)
        onset_frames = librosa.onset.onset_detect(
            y=y,
            sr=sr,
            hop_length=512,
            backtrack=True,
            pre_max=3,
            pre_avg=3,
            post_max=3,
            post_avg=3,
            delta=0.5,
            wait=10
        )
        onset_times = librosa.frames_to_time(onset_frames, sr=sr, hop_length=512)

        # Beat tracking using Librosa
        tempo, beat_frames = librosa.beat.beat_track(
            y=y,
            sr=sr,
            hop_length=512,
            start_bpm=min_bpm
        )
        # Ensure tempo is a scalar
        if isinstance(tempo, np.ndarray):
            tempo = float(tempo[0])
        else:
            tempo = float(tempo)
        beat_times = librosa.frames_to_time(beat_frames, sr=sr, hop_length=512)

        # Convert onset times to sample positions
        snap_points = [
            {
                "sample": int(t * sr),
                "strength": 1.0  # Librosa onset doesn't provide confidence per onset
            }
            for t in onset_times
        ]

        # Filter out snap points beyond audio length
        max_sample = int(duration * sr)
        snap_points = [p for p in snap_points if 0 <= p["sample"] < max_sample]

        result = {
            "bpm": float(tempo),
            "sample_rate": float(sr),
            "duration": float(duration),
            "snap_points": snap_points,
            "beat_positions": [float(t) for t in beat_times]  # optional reference
        }

        return result

    except Exception as e:
        return {
            "error": str(e),
            "bpm": 120.0,
            "sample_rate": 44100.0,
            "duration": 0.0,
            "snap_points": [],
            "beat_positions": []
        }


def main():
    parser = argparse.ArgumentParser(description="Analyze audio with Librosa")
    parser.add_argument("input", help="Input audio file (WAV, FLAC, etc.)")
    parser.add_argument("output", help="Output JSON file with snap points")
    parser.add_argument("--min-bpm", type=float, default=60, help="Minimum BPM")
    parser.add_argument("--max-bpm", type=float, default=200, help="Maximum BPM")
    args = parser.parse_args()

    result = analyze_audio(args.input, args.min_bpm, args.max_bpm)

    with open(args.output, "w") as f:
        json.dump(result, f, indent=2)

    if "error" in result:
        print(f"Error: {result['error']}", file=sys.stderr)
        sys.exit(1)
    else:
        print(f"Analyzed: {len(result['snap_points'])} snap points, {result['bpm']:.1f} BPM")


if __name__ == "__main__":
    main()

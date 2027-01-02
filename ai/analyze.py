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


def analyze_audio(audio_path, bpm=120.0):
    """
    Analyze audio file using Librosa to extract:
    - Onset times (snap points) - strictly based on user-provided BPM
    - No automatic BPM detection
    """
    try:
        # Load audio
        y, sr = librosa.load(audio_path, sr=None, mono=True)
        if y is None or len(y) == 0:
            raise ValueError("Could not load audio file")

        duration = len(y) / sr

        # Onset detection using Librosa (more aggressive parameters)
        onset_frames = librosa.onset.onset_detect(
            y=y,
            sr=sr,
            hop_length=512,
            backtrack=True,
            pre_max=1,        # reduced from 3 for more sensitivity
            pre_avg=1,        # reduced from 3 for more sensitivity
            post_max=1,       # reduced from 3 for more sensitivity
            post_avg=1,       # reduced from 3 for more sensitivity
            delta=0.3,        # reduced from 0.5 for more sensitivity
            wait=5            # reduced from 10 for more sensitivity
        )
        onset_times = librosa.frames_to_time(onset_frames, sr=sr, hop_length=512)

        # Generate synthetic beat positions based on provided BPM
        beat_times = []
        t = 0.0
        beat_interval = 60.0 / bpm
        while t < duration:
            beat_times.append(t)
            t += beat_interval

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
            "bpm": float(bpm),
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
    parser.add_argument("--bpm", type=float, default=120.0, help="BPM (required, no auto-detection)")
    args = parser.parse_args()

    result = analyze_audio(args.input, args.bpm)

    with open(args.output, "w") as f:
        json.dump(result, f, indent=2)

    if "error" in result:
        print(f"Error: {result['error']}", file=sys.stderr)
        sys.exit(1)
    else:
        print(f"Analyzed: {len(result['snap_points'])} snap points, {result['bpm']:.1f} BPM")


if __name__ == "__main__":
    main()

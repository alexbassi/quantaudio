#!/usr/bin/env python3
"""
Madmom wrapper for Quantaudio audio analysis.
Generates snap points and BPM estimation from audio file.

Usage:
    python analyze.py input.wav output.json [--min-bpm 60] [--max-bpm 200]
"""

import sys
import json
import argparse
import numpy as np
from madmom.features.beats import DBNBeatTrackingProcessor, BeatTrackingProcessor
from madmom.features.downbeats import DBNDownBeatTrackingProcessor
from madmom.features.onsets import OnsetProcessor, RNNOnsetProcessor
from madmom.audio.signal import SignalProcessor, LoudnessProcessor
from madmom.audio.stft import ShortTimeFourierTransformProcessor
from madmom.audio.spectrogram import LogarithmicFilteredSpectrogramProcessor
from madmom.processors import SequentialProcessor


def analyze_audio(audio_path, min_bpm=60, max_bpm=200):
    """
    Analyze audio file using Madmom to extract:
    - BPM estimate
    - Onset times (snap points)
    - Beat positions (optional, for reference)
    """
    try:
        # Load audio
        sig = SignalProcessor()(audio_path)
        if sig is None or len(sig) == 0:
            raise ValueError("Could not load audio file")

        sample_rate = SignalProcessor.sample_rate
        duration = len(sig) / sample_rate

        # Onset detection using RNN (state-of-the-art)
        onset_processor = RNNOnsetProcessor()
        onsets = onset_processor(audio_path)

        # Beat tracking using DBN (Dynamic Bayesian Network)
        beat_processor = DBNBeatTrackingProcessor(
            min_bpm=min_bpm,
            max_bpm=max_bpm,
            fps=100
        )
        beats = beat_processor(audio_path)

        # Estimate BPM from beats
        if len(beats) > 1:
            intervals = np.diff(beats)
            bpm = 60.0 / np.median(intervals)
        else:
            bpm = 120.0  # fallback

        # Convert onset times to sample positions
        snap_points = [
            {
                "sample": int(t * sample_rate),
                "strength": 1.0  # Madmom RNN doesn't provide confidence per onset
            }
            for t in onsets
        ]

        # Filter out snap points beyond audio length
        max_sample = int(duration * sample_rate)
        snap_points = [p for p in snap_points if 0 <= p["sample"] < max_sample]

        result = {
            "bpm": float(bpm),
            "sample_rate": float(sample_rate),
            "duration": float(duration),
            "snap_points": snap_points,
            "beat_positions": [float(t) for t in beats]  # optional reference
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
    parser = argparse.ArgumentParser(description="Analyze audio with Madmom")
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

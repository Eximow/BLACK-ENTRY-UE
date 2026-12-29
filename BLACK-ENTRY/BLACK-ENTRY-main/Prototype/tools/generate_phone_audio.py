#!/usr/bin/env python3
"""Generate the embedded English phone call using eSpeak NG (offline, no runtime dependency).

Install once: python -m pip install espeakng-loader numpy
Run from any directory: python Prototype/tools/generate_phone_audio.py
"""
import argparse
import base64
import ctypes
import math
from pathlib import Path
import wave

import numpy as np
import espeakng_loader

DIALOGUE = [
    ("YOU", "Black Entry precinct. This line is open. Who am I speaking to?", 4.8, False),
    ("ANONYMOUS CALLER", "Please, listen to me. There has been a terrorist attack on the Meridian building.", 6.2, True),
    ("YOU", "An attack? Where exactly is the building? Are you safe?", 4.8, False),
    ("ANONYMOUS CALLER", "North entrance, on Meridian Street. I can hear gunfire. People are trapped upstairs.", 6.5, True),
    ("YOU", "Stay on the line. I am sending units. Can you see how many attackers there are?", 6.0, False),
    ("ANONYMOUS CALLER", "I saw two, maybe three. Please, help us. I don't know how long we can hide.", 6.3, True),
    ("YOU", "Keep out of sight. Do not open the door unless you hear a police officer identify themselves.", 6.8, False),
    ("ANONYMOUS CALLER", "Okay. I can hear sirens. Please hurry. I have to go.", 4.8, True),
    ("YOU", "Stay safe. We are on our way. I will alert dispatch now.", 4.8, False),
]
RATE = 16000
CALLBACK = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.POINTER(ctypes.c_short), ctypes.c_int, ctypes.c_void_p)


def synthesize(lib, text, caller, native):
    voice = b"en-us+f3" if caller else b"en-us+m3"
    if lib.espeak_SetVoiceByName(voice) != 0:
        raise RuntimeError(f"Voice unavailable: {voice!r}")
    lib.espeak_SetParameter(1, 143 if caller else 148, 0)
    lib.espeak_SetParameter(2, 100, 0)
    lib.espeak_SetParameter(3, 60 if caller else 42, 0)
    lib.espeak_SetParameter(4, 55 if caller else 48, 0)
    chunks = []
    @CALLBACK
    def callback(wav, count, events):
        if wav and count > 0:
            chunks.append(np.ctypeslib.as_array(wav, shape=(count,)).copy())
        return 0

    lib.espeak_SetSynthCallback(callback)
    data = text.encode("utf-8")
    if lib.espeak_Synth(data, len(data) + 1, 0, 1, 0, 1, None, None) != 0:
        raise RuntimeError("eSpeak synthesis failed")
    lib.espeak_Synchronize()
    lib.espeak_SetSynthCallback(CALLBACK())
    if not chunks:
        raise RuntimeError("eSpeak produced no samples")
    raw = np.concatenate(chunks).astype(np.float64) / 32768.0
    threshold = max(0.004, float(np.max(np.abs(raw))) * 0.012)
    active = np.where(np.abs(raw) > threshold)[0]
    if not len(active):
        raise RuntimeError("eSpeak produced silence")
    start = max(0, int(active[0]) - int(native * 0.025))
    end = min(len(raw), int(active[-1]) + int(native * 0.07))
    raw = raw[start:end]
    positions = np.arange(0, len(raw) * RATE / native, dtype=np.float64) * native / RATE
    samples = np.interp(positions, np.arange(len(raw)), raw)
    # A narrow telephone band, mild compression, and very quiet line noise.
    freq = np.fft.rfftfreq(len(samples), 1.0 / RATE)
    low = 1.0 / (1.0 + (240.0 / np.maximum(freq, 1.0)) ** 4)
    high = 1.0 / (1.0 + (freq / 3150.0) ** 6)
    samples = np.fft.irfft(np.fft.rfft(samples) * low * high, n=len(samples))
    peak = max(float(np.max(np.abs(samples))), 1e-6)
    samples = np.tanh(samples / peak * 1.35) / math.tanh(1.35) * 0.78
    rng = np.random.default_rng(1729 + len(text))
    samples += rng.normal(0, 0.0013, len(samples))
    fade = min(int(RATE * 0.015), len(samples) // 3)
    if fade:
        samples[:fade] *= np.linspace(0, 1, fade)
        samples[-fade:] *= np.linspace(1, 0, fade)
    return samples


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--header", type=Path, default=Path(__file__).resolve().parents[1] / "src/audio/PhoneCall.h")
    parser.add_argument("--wav", type=Path)
    args = parser.parse_args()
    lib = espeakng_loader.load_library()
    if not lib:
        raise RuntimeError("eSpeak NG shared library not found")
    lib.espeak_Initialize.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_char_p, ctypes.c_int]
    lib.espeak_Initialize.restype = ctypes.c_int
    lib.espeak_SetVoiceByName.argtypes = [ctypes.c_char_p]
    lib.espeak_SetVoiceByName.restype = ctypes.c_int
    lib.espeak_SetParameter.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int]
    lib.espeak_SetParameter.restype = ctypes.c_int
    lib.espeak_Synth.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_uint, ctypes.c_int, ctypes.c_uint, ctypes.c_uint, ctypes.c_void_p, ctypes.c_void_p]
    lib.espeak_Synth.restype = ctypes.c_int
    lib.espeak_Synchronize.argtypes = []
    lib.espeak_Synchronize.restype = ctypes.c_int
    lib.espeak_SetSynthCallback.argtypes = [CALLBACK]
    lib.espeak_SetSynthCallback.restype = None
    native = lib.espeak_Initialize(1, 0, espeakng_loader.get_data_path().encode(), 0)
    if native <= 0:
        raise RuntimeError("eSpeak NG initialization failed")

    combined = np.zeros(int(RATE * 0.28), dtype=np.float64)
    timings = []
    cursor = len(combined) / RATE
    for speaker, text, minimum, caller in DIALOGUE:
        samples = synthesize(lib, text, caller, native)
        actual = len(samples) / RATE
        duration = max(minimum, actual + 0.35)
        start = cursor
        end = start + duration
        timings.append((speaker, text, start, end, caller))
        combined = np.concatenate((combined, samples, np.zeros(int(round((duration - actual) * RATE)))))
        cursor = end
        print(f"{speaker:18} {start:6.2f}–{end:6.2f}s  speech {actual:5.2f}s  {text}")
    encoded = np.clip(np.round((combined + 1.0) * 127.5), 0, 255).astype(np.uint8)
    b64 = base64.b64encode(encoded.tobytes()).decode("ascii")
    lines = [b64[i:i + 120] for i in range(0, len(b64), 120)]
    header = ["#pragma once", "// Generated by tools/generate_phone_audio.py; offline eSpeak NG English telephone voices.",
              "namespace be {", "struct PhoneDialogueLine { const char* speaker; const char* text; float start; float end; bool caller; };",
              "inline constexpr unsigned kPhoneAudioRate = 16000;", f"inline constexpr float kPhoneCallDuration = {cursor:.6f}f;",
              f"inline constexpr unsigned kPhoneAudioSamples = {len(encoded)};", "inline constexpr PhoneDialogueLine kPhoneDialogue[] = {"]
    for speaker, text, start, end, caller in timings:
        text = text.replace('"', '\\"')
        header.append(f'    {{"{speaker}", "{text}", {start:.6f}f, {end:.6f}f, {str(caller).lower()}}},')
    header += ["};", "inline constexpr unsigned kPhoneDialogueCount = sizeof(kPhoneDialogue) / sizeof(kPhoneDialogue[0]);", "inline constexpr const char* kPhoneAudioBase64[] = {"]
    header += [f'    "{line}",' for line in lines]
    header += ["};", "inline constexpr unsigned kPhoneAudioChunks = sizeof(kPhoneAudioBase64) / sizeof(kPhoneAudioBase64[0]);", "} // namespace be", ""]
    args.header.parent.mkdir(parents=True, exist_ok=True)
    args.header.write_text("\n".join(header), encoding="ascii")
    if args.wav:
        args.wav.parent.mkdir(parents=True, exist_ok=True)
        with wave.open(str(args.wav), "wb") as out:
            out.setnchannels(1); out.setsampwidth(2); out.setframerate(RATE)
            out.writeframes(np.round(combined * 32767).astype("<i2").tobytes())
    print(f"Wrote {args.header} ({len(encoded)} samples, {len(b64)} base64 bytes, {cursor:.2f}s)")


if __name__ == "__main__":
    main()

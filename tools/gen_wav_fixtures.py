#!/usr/bin/env python3
"""Generate the deterministic WAV fixtures used by test_audio and the audio example."""
import math
import pathlib
import struct
import wave

ROOT = pathlib.Path(__file__).resolve().parent.parent


def write_wav(path, frames, rate, channels, sampwidth=2):
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(channels)
        w.setsampwidth(sampwidth)
        w.setframerate(rate)
        w.writeframes(bytes(frames))


def sine_frames(rate, channels, seconds, freq, amp):
    n = int(round(rate * seconds))
    out = bytearray()
    for i in range(n):
        v = int(round(amp * math.sin(2.0 * math.pi * freq * i / rate)))
        for _ in range(channels):
            out += struct.pack("<h", v)
    return out, n


def main():
    out = ROOT / "tests" / "fixtures" / "audio"
    out.mkdir(parents=True, exist_ok=True)

    data, _ = sine_frames(48000, 2, 0.25, 440.0, 12000)
    write_wav(out / "sine440_48k_s16_stereo_0.25s.wav", data, 48000, 2)
    data, _ = sine_frames(22050, 1, 0.5, 660.0, 10000)
    write_wav(out / "sine660_22050_s16_mono_0.5s.wav", data, 22050, 1)
    data, _ = sine_frames(44100, 1, 0.25, 330.0, 10000)
    write_wav(out / "sine330_44100_s16_mono_0.25s.wav", data, 44100, 1)

    # 8-bit unsigned ramp (dr_wav converts u8 -> s16: (v - 128) * 256).
    write_wav(out / "ramp8_8k_u8_mono.wav", bytes([128, 160, 192, 224, 255, 96, 64, 32]),
              8000, 1, sampwidth=1)

    # 64-frame mono click: first frame 20000 then silence.
    click = struct.pack("<h", 20000) + b"\x00\x00" * 63
    write_wav(out / "short_click_48k_s16_mono.wav", click, 48000, 1)

    (out / "bad_header.wav").write_bytes(b"not a wav file at all")

    # Valid header with 3 channels (must be rejected by the loader).
    data, _ = sine_frames(48000, 3, 0.01, 440.0, 1000)
    write_wav(out / "three_channel.wav", data, 48000, 3)

    # Header claims 100 frames but only 10 frames of data follow.
    frames = bytearray()
    for i in range(10):
        frames += struct.pack("<h", i * 100)
    hdr = b"RIFF" + struct.pack("<I", 36 + 100 * 2) + b"WAVE"
    hdr += b"fmt " + struct.pack("<IHHIIHH", 16, 1, 1, 48000, 96000, 2, 16)
    hdr += b"data" + struct.pack("<I", 100 * 2)
    (out / "truncated.wav").write_bytes(hdr + bytes(frames))

    print("fixtures written to", out)


if __name__ == "__main__":
    main()

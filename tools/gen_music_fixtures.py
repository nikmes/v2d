#!/usr/bin/env python3
"""Generate deterministic music fixtures (WAV/OGG/MP3/QOA) for tests and examples.

Requires ffmpeg (libvorbis + libmp3lame) and a host C compiler; QOA is encoded by
tools/qoa_encode.c compiled against third_party/qoa/qoa.h.
"""
import math
import pathlib
import struct
import subprocess
import tempfile
import wave

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "tests" / "fixtures" / "music"


def write_sine_wav(path, rate, channels, frames, freq, amp):
    path.parent.mkdir(parents=True, exist_ok=True)
    data = bytearray()
    for i in range(frames):
        v = int(round(amp * math.sin(2.0 * math.pi * freq * i / rate)))
        for _ in range(channels):
            data += struct.pack("<h", v)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(channels)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(bytes(data))


def run(cmd):
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="v2d_music_"))
    qoaenc = tmp / "qoa_encode"
    run(["cc", "-I", str(ROOT / "third_party" / "qoa"), str(ROOT / "tools" / "qoa_encode.c"),
         "-lm", "-o", str(qoaenc)])

    def g(name, rate, channels, frames, freq, amp, encoders):
        wav = OUT / f"{name}.wav"
        write_sine_wav(wav, rate, channels, frames, freq, amp)
        if "ogg" in encoders:
            run(["ffmpeg", "-y", "-i", str(wav), "-c:a", "libvorbis", "-q:a", "3",
                 "-fflags", "+bitexact", "-flags:a", "+bitexact", str(OUT / f"{name}.ogg")])
        if "mp3" in encoders:
            run(["ffmpeg", "-y", "-i", str(wav), "-c:a", "libmp3lame", "-b:a", "128k",
                 "-fflags", "+bitexact", "-flags:a", "+bitexact", str(OUT / f"{name}.mp3")])
        if "qoa" in encoders:
            run([str(qoaenc), str(OUT / f"{name}.qoa"), str(rate), str(channels), str(frames),
                 str(freq), str(amp)])

    g("tone48k_s16_mono", 48000, 1, 24000, 440.0, 12000.0, ("ogg", "mp3", "qoa"))
    g("tone44k_s16_stereo", 44100, 2, 22050, 330.0, 10000.0, ("ogg", "mp3"))
    g("tone22k_s16_mono", 22050, 1, 11025, 660.0, 10000.0, ("qoa",))

    (OUT / "bad.ogg").write_bytes(b"not an ogg stream")
    (OUT / "bad.mp3").write_bytes(b"not an mp3 stream")
    (OUT / "bad.qoa").write_bytes(b"not a qoa file")

    # Six-channel OGG (must be rejected by the loader).
    wav6 = tmp / "six.wav"
    data = bytearray()
    for i in range(4800):
        v = int(round(1000 * math.sin(2.0 * math.pi * 440.0 * i / 48000)))
        for _ in range(6):
            data += struct.pack("<h", v)
    with wave.open(str(wav6), "wb") as w:
        w.setnchannels(6)
        w.setsampwidth(2)
        w.setframerate(48000)
        w.writeframes(bytes(data))
    run(["ffmpeg", "-y", "-i", str(wav6), "-c:a", "libvorbis", "-q:a", "3",
         "-fflags", "+bitexact", "-flags:a", "+bitexact", str(OUT / "six_channel.ogg")])

    print("music fixtures written to", OUT)
    for p in sorted(OUT.iterdir()):
        print(f"  {p.name}: {p.stat().st_size} bytes")


if __name__ == "__main__":
    main()

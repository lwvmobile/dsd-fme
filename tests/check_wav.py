#!/usr/bin/env python3
"""Compare DSD-FME symbol captures from regular WAVs, raw PCM and real POSIX FIFOs."""
import argparse
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile


def chunk(tag, data):
    return tag + struct.pack("<I", len(data)) + data + bytes(len(data) % 2)


def wave_data(rate, pcm, before=b"", after=b"", channels=1):
    fmt = struct.pack("<HHIIHH", 1, channels, rate, 2*channels*rate, 2*channels, 16)
    return chunk(b"RIFF", b"WAVE" + chunk(b"fmt ", fmt) + before + chunk(b"data", pcm) + after)


def capture(exe, rate, name, data, fifo=False, reject=None):
    with tempfile.TemporaryDirectory(prefix="dsdwav-") as tmp:
        folder = Path(tmp)
        cmd = [exe, "-fm", "-l", "-c", "symbols.bin", "-i", name, "-o", "null"]
        if rate == 96000:
            cmd[3:3] = ["-s", "96000"]
        writer = None
        if fifo:
            # The reader must open the FIFO by name. Give it no input on stdin.
            os.mkfifo(folder/name, 0o600)
            (folder/"source").write_bytes(data)
            writer = subprocess.Popen([sys.executable, "-c",
                "import sys; from pathlib import Path; Path(sys.argv[1]).write_bytes(Path('source').read_bytes())",
                name], cwd=tmp)
        elif name != "-":
            (folder/name).write_bytes(data)
        try:
            p = subprocess.run(cmd, input=data if name == "-" else b"", cwd=tmp,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=15)
            if writer and not p.returncode and writer.wait(timeout=5) != 0:
                raise RuntimeError("FIFO writer failed for " + name)
        finally:
            if writer and writer.poll() is None:
                writer.kill()
                writer.wait()
        log = p.stdout.decode(errors="replace")
        output = folder/"symbols.bin"
        buf = output.read_bytes() if output.is_file() else b""
        if reject is not None:
            if p.returncode != 1 or buf or reject not in log:
                raise RuntimeError(f"Expected clean rejection of {name} with {reject!r}\n{log[-900:]}")
        elif p.returncode or not buf:
            raise RuntimeError(f"Capture failed for {name} (exit {p.returncode})\n{log[-900:]}")
        return buf


def check(exe, rate, before):
    pcm = (struct.pack("<h", 3500)*(rate//2400) + struct.pack("<h", -3500)*(rate//2400))*120
    ref = capture(exe, rate, "reference.pcm", pcm)
    if len(ref) != 240 or set(ref) != {1, 3}:
        raise ValueError(f"Invalid PCM control at {rate} Hz, got {len(ref)} symbols")
    print(f"{rate} Hz PCM control OK ({len(ref)} symbols)")
    if before:
        for name, pipe in [("reference.pcm", False), ("file", False), ("feed", True)]:
            if capture(before, rate, name, pcm, pipe) != ref:
                raise ValueError(f"Changed original control {name}")
        print("Original PCM, extensionless file and extensionless FIFO match")
    for name in ("file", "input.unknown", "-"):
        if capture(exe, rate, name, pcm) != ref:
            raise ValueError("Raw PCM mismatch for " + name)
    for name in ("feed", "./stream", "stream.pcm", "stream.wav", "stream.unknown"):
        if capture(exe, rate, name, pcm, True) != ref:
            raise ValueError("FIFO PCM mismatch for " + name)
        print("FIFO", name, "PASS")
    variants = [("a.wav", b"", b""), ("a.WAV", chunk(b"JUNK", bytes(28)), b""),
                ("a.WaV", b"", chunk(b"JUNK", bytes(201)))]
    for level in (3500,-3500):
        marker = bytes(10) + struct.pack("<7h", *([level]*7)) + bytes(8)
        variants.append((f"marker{level}.wav", chunk(b"JUNK", marker), b""))
    for name, pre, post in variants:
        if capture(exe, rate, name, wave_data(rate, pcm, pre, post)) != ref:
            raise ValueError("WAV mismatch for " + name)
    capture(exe, rate, "raw.wav", pcm, reject=".pcm")
    capture(exe, rate, "stereo.wav", wave_data(rate, pcm, channels=2), reject="Expected mono")
    capture(exe, rate, "rate.wav", wave_data(144000-rate, pcm), reject="Expected mono")
    capture(exe, rate, "broken.wav", b"RIFF"+struct.pack("<I",196)+b"WAVE"+bytes(192), reject="Cannot open")
    print(f"{rate} Hz PASS (raw, WAV, FIFO and rejection cases)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("decoder")
    parser.add_argument("--before", help="Optional original binary for raw input comparisons")
    parser.add_argument("--rate", type=int, choices=[48000,96000])
    args = parser.parse_args()
    if not hasattr(os, "mkfifo"):
        parser.error("Use a POSIX host with FIFO support, e.g. Linux or WSL")
    def resolve(name):
        p = shutil.which(name)
        if not p:
            raise FileNotFoundError(name)
        return str(Path(p).resolve())
    exe = resolve(args.decoder)
    before = resolve(args.before) if args.before else None
    for rate in ([args.rate] if args.rate else [48000,96000]):
        check(exe, rate, before)
    print("WAV/FIFO PASS")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as exc:
        sys.exit("FAIL: "+str(exc))

"""Replay an audible Moog House autosave on a disposable PlayEmu card."""
import argparse
import array
import shutil
import subprocess
import tempfile
import time
import wave
from pathlib import Path

from check_m7_integration import u32
from check_save_integration import boot, click, pad, stop, wait_for


def replay(args, card):
    listing = subprocess.check_output([str(args.nm), str(args.elf)], text=True)
    symbols = {fields[2]: int(fields[0], 16) for line in listing.splitlines()
               if len(fields := line.split()) == 3}
    wav = card.with_suffix(".replay.wav")
    windows = []
    proc = boot(args, card, "replay")

    def read(name):
        return u32(proc, symbols[name])

    def details():
        return {name: read(name) for name in ("g_seq_overdue_events", "g_seq_empty_blocks",
                                              "g_start_preemptions", "g_guard_count") if name in symbols}

    def check(playing):
        if read("g_playing") != playing:
            raise RuntimeError(f"expected playing={playing}")
        for name in ("g_stall_record", "hal_audio_underruns"):
            if name == "g_stall_record" and name not in symbols:
                continue  # Only older diagnostic images kept a reset record.
            value = read(name)
            if value:
                raise RuntimeError(f"{name}={value}")

    try:
        wait_for(proc, symbols["g_status"], b"RESUMED AUTOSAVE", args.machine, 12)
        time.sleep(1)
        for cycle in range(9):
            before = read("g_seq_late")
            play_begin = wav.stat().st_size
            interrupted = read("g_start_preemptions") if "g_start_preemptions" in symbols else None
            click(proc, 340, 410)
            started = read("g_seq_late")
            if interrupted is not None and read("g_start_preemptions") == interrupted:
                raise RuntimeError("test did not interrupt START")
            print(f"cycle {cycle + 1} late count before/start {before}/{started}", flush=True)
            for _ in range(30 if cycle == 0 else 1):
                heartbeat = read("g_main_heartbeat")
                audio = read("hal_audio_cb_count")
                time.sleep(1)
                check(1)
                current = read("g_seq_late")
                if current != started:
                    raise RuntimeError(f"cycle {cycle + 1} second {_ + 1} late count "
                                       f"{started} -> {current}, callbacks {audio}, "
                                       f"{details()}")
                if heartbeat == read("g_main_heartbeat") or audio == read("hal_audio_cb_count"):
                    raise RuntimeError(f"foreground or audio stalled in cycle {cycle + 1}")
            play_end = wav.stat().st_size
            click(proc, 340, 410)
            heartbeat = read("g_main_heartbeat")
            time.sleep(2)
            check(0)
            if heartbeat == read("g_main_heartbeat") or read("g_seq_sent") != read("g_seq_ack"):
                raise RuntimeError(f"cycle {cycle + 1} Stop stalled or command still pending")
            windows.append((play_begin, play_end, wav.stat().st_size))
        if read("g_seq_late"):
            raise RuntimeError(f"late count increased during transport changes {details()}")
        if "g_main_pad_events" in symbols:
            pad(proc, 5, 19)  # MIX
            events = read("g_main_pad_events")
            pad(proc, 0, 0)  # Track 1 mute on the disposable card
            if events == read("g_main_pad_events"):
                raise RuntimeError("no left pad event after final Stop")
            check(0)
    finally:
        stop(proc)

    with wave.open(str(wav)) as recording:
        if recording.getsampwidth() != 2 or recording.getnframes() < 30 * recording.getframerate():
            raise RuntimeError("missing or incomplete PCM")
        samples = array.array("h", recording.readframes(recording.getnframes()))
        tail = recording.getframerate() * recording.getnchannels() // 2
        # QEMU writes PCM continuously, finalizing the header at shutdown.
        # Use byte offsets so host scheduling jitter cannot shift the windows.
        header = wav.stat().st_size - len(samples) * 2
        peaks = []
        for cycle, offsets in enumerate(windows, 1):
            begin, end, stopped = (max(0, (n - header) // 2) for n in offsets)
            if end - begin < tail or stopped - end < tail:
                raise RuntimeError(f"cycle {cycle} incomplete PCM")
            peak = max(map(abs, samples[begin:end]))
            residual = max(map(abs, samples[stopped - tail:stopped]))
            if not peak or residual:
                raise RuntimeError(f"cycle {cycle} playback peak {peak}, stopped peak {residual}")
            peaks.append(peak)
        print(f"{args.machine} nine audible cycles, peaks {peaks}, all tails silent")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("qemu", "nm", "elf", "image", "sd-card"):
        parser.add_argument("--" + option, type=Path, required=True)
    parser.add_argument("--machine", choices=("play-rt", "play-plus"), required=True)
    args = parser.parse_args()
    if not args.sd_card.is_file():
        parser.error("supply a regular SD image file")
    with tempfile.TemporaryDirectory() as directory:
        replay(args, shutil.copyfile(args.sd_card, Path(directory) / "card.img"))

#!/usr/bin/env python3
"""Verify an independently extracted flash window against the linked app."""
import argparse
from pathlib import Path


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("app", type=Path)
    parser.add_argument("extracted", type=Path)
    parser.add_argument("--app-offset", type=lambda value: int(value, 0), default=0)
    args = parser.parse_args()
    app = args.app.read_bytes()
    extracted = args.extracted.read_bytes()
    if args.app_offset < 0 or len(extracted) < args.app_offset + len(app):
        raise SystemExit("extracted application window is too short")
    if extracted[args.app_offset:args.app_offset + len(app)] != app:
        raise SystemExit("extracted application differs from linked binary")
    if any(b != 0xff for b in extracted[args.app_offset + len(app):]):
        raise SystemExit("extracted application has invalid erased-flash padding")
    print(f"application matches; "
          f"{len(extracted) - args.app_offset - len(app)} erased bytes")


if __name__ == "__main__":
    main()

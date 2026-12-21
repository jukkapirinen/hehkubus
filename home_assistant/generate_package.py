#!/usr/bin/env python3
"""Generate a Home Assistant package YAML for any HehkuBus device_id.

Usage:
    python home_assistant/generate_package.py <device_id> [display_name]

Example:
    python home_assistant/generate_package.py s2bench "s2bench"
    python home_assistant/generate_package.py caddy "VW Caddy"
"""
import sys
from pathlib import Path


def main() -> int:
    if len(sys.argv) < 2:
        print("Usage: python home_assistant/generate_package.py <device_id> [display_name]")
        return 1

    dev_id = sys.argv[1].strip().lower().replace("-", "_").replace(" ", "_")
    display = sys.argv[2].strip() if len(sys.argv) >= 3 else dev_id

    src = Path(__file__).parent / "hehkubus_package.yaml"
    out = Path(__file__).parent / f"{dev_id}_package.yaml"

    text = src.read_text(encoding="utf-8")
    # Replace display names first, then lowercase entity/secret IDs
    text = text.replace("HehkuBus", display)
    text = text.replace("hehkubus", dev_id)

    out.write_text(text, encoding="utf-8")
    print(f"Generated {out}")
    print(f"Add `{dev_id}_webhook_id: \"<random_secret>\"` to Home Assistant /config/secrets.yaml")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

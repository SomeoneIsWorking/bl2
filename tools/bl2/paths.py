"""Repository locations every tool agrees on."""

from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
VENDOR_SHARED = ROOT / "vendor" / "shared"
DECOMP = ROOT / "external" / "bl2-decomp"
BUILD = ROOT / "build"
DOTENV = ROOT / ".env"

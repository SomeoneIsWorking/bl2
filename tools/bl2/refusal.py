"""The one way a tool stops: a message naming what is missing and how to supply it."""

from typing import NoReturn


def refuse(message: str) -> NoReturn:
    raise SystemExit(f"bl2: {message}")

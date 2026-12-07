"""Canonical supported OS × CrowPanel build-target matrix.

A target describes what the current source snapshot can actually build.
Do not infer a target from the chip model or default to a panel. The running
firmware can report its profile over the future Horizon Service Tool API;
ROM-only recovery may require explicit panel selection.
"""
from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class BuildTarget:
    os_id: str
    panel: str
    display_name: str
    meshtastic_env: str
    overlay: str
    workspace: str
    supported: bool = True
    reason: str = ""


TARGETS = {
    ("horizon", "35"): BuildTarget(
        "horizon", "35", 'CrowPanel Advance 3.5" (480x320, SPI)',
        "elecrow-adv-35-tft", "fw/overlay.py",
        "firmware-hz-horizon",
    ),
    ("hermes", "35"): BuildTarget(
        "hermes", "35", 'CrowPanel Advance 3.5" (480x320, SPI)',
        "elecrow-adv-35-germes", "fw/overlay_hermes.py",
        "firmware-hz-hermes",
    ),
    ("hermes", "50"): BuildTarget(
        "hermes", "50", 'CrowPanel Advance 5.0" (800x480, RGB)',
        "elecrow-adv-50-germes", "fw/overlay_hermes.py",
        "firmware-hz-hermes",
    ),
    ("hermes", "70"): BuildTarget(
        "hermes", "70", 'CrowPanel Advance 7.0" (800x480, RGB)',
        "elecrow-adv-70-germes", "fw/overlay_hermes.py",
        "firmware-hz-hermes",
    ),
}


def resolve_target(os_id: str, panel: str) -> BuildTarget:
    """Return a supported, explicit target; never select a fallback board."""
    key = (str(os_id).strip().lower(), str(panel).strip())
    target = TARGETS.get(key)
    if target is None:
        if key[0] == "horizon" and key[1] in ("50", "70"):
            raise ValueError(
                f"Horizon is not yet ported to the {key[1]} panel in the "
                "current source snapshot; do not flash a Hermes image instead"
            )
        raise ValueError(
            f"unsupported OS/panel pair: {key[0]!r}/{key[1]!r}; "
            "choose horizon/35 or hermes/35, hermes/50, hermes/70"
        )
    return target


def supported_targets() -> tuple[BuildTarget, ...]:
    return tuple(TARGETS[key] for key in sorted(TARGETS))

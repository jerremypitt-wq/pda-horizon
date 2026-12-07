#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Unified package entry point for Horizon and Hermes firmware profiles."""
from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

try:
    from .target_matrix import resolve_target, supported_targets
except ImportError:  # Running as: python tools/build/package.py
    from target_matrix import resolve_target, supported_targets

ROOT = Path(__file__).resolve().parents[2]
PACKAGERS = {
    "horizon": ROOT / "tools" / "build" / "horizon_package.py",
    "hermes": ROOT / "tools" / "build" / "hermes_package.py",
}


def choose_os() -> str | None:
    print("\nДля какой ОС создать пакет?")
    print("  1 — Горизонт")
    print("  2 — Гермес")
    print("  0 — отмена")
    while True:
        try:
            choice = input("Твой выбор: ").strip()
        except (EOFError, KeyboardInterrupt):
            print("\nУпаковка отменена.")
            return None
        if choice == "1":
            return "horizon"
        if choice == "2":
            return "hermes"
        if choice == "0":
            return None
        print("Введи 1, 2 или 0.")


def choose_panel(os_id: str) -> str | None:
    targets = [t for t in supported_targets() if t.os_id == os_id]
    print(f"\nПакет под какую панель для {os_id}?")
    for number, target in enumerate(targets, 1):
        print(f"  {number} — {target.display_name}")
    print("  0 — отмена")
    while True:
        try:
            choice = input("Твой выбор: ").strip()
        except (EOFError, KeyboardInterrupt):
            print("\nУпаковка отменена.")
            return None
        if choice == "0":
            return None
        if choice.isdigit() and 1 <= int(choice) <= len(targets):
            return targets[int(choice) - 1].panel
        print(f"Введи число от 1 до {len(targets)} или 0.")


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description="Упаковка Horizon / Hermes в полевой ZIP.")
    parser.add_argument("--os", dest="os_id", choices=("horizon", "hermes"))
    parser.add_argument("--panel", choices=("35", "50", "70"))
    parser.add_argument("--all", action="store_true", help="упаковать все уже собранные панели (только Hermes)")
    parser.add_argument("--out", default="")
    parser.add_argument("--name", default="")
    parser.add_argument("--flash-mode", default="")
    parser.add_argument("--flash-freq", default="")
    parser.add_argument("--flash-size", default="")
    parser.add_argument("--boot-app0", default="")
    parser.add_argument("--force", action="store_true")
    parser.add_argument("--no-zip", action="store_true")
    parser.add_argument("--no-fs", action="store_true", help="пакет без LittleFS (только Hermes)")
    parser.add_argument("--unique", action="store_true", help="не перезаписывать пакет (только Hermes)")
    args = parser.parse_args(argv)

    os_id = args.os_id or choose_os()
    if os_id is None:
        print("ОС не выбрана. Упаковка не запускалась.")
        return 2
    if args.all and (args.panel or os_id != "hermes"):
        print("ОШИБКА: --all доступен только для Hermes и несовместим с --panel.")
        return 2

    panel = args.panel
    if not args.all and panel is None:
        panel = choose_panel(os_id)
    if not args.all and panel is None:
        print("Плата не выбрана. Упаковка не запускалась.")
        return 2

    if args.all:
        if args.out:
            print("ОШИБКА: --out несовместим с --all.")
            return 2
    else:
        try:
            target = resolve_target(os_id, panel)
        except ValueError as exc:
            print(f"ОШИБКА: {exc}")
            return 2
        print(f"\nЦель пакета: {target.display_name}, ОС {target.os_id}.")

    if os_id == "horizon" and (args.no_fs or args.unique):
        print("ОШИБКА: --no-fs и --unique пока поддерживаются только Hermes.")
        return 2
    if os_id == "horizon" and (args.name or args.flash_mode or args.flash_freq or args.flash_size
                               or args.boot_app0) and not args.out:
        print("ОШИБКА: параметры manifest/flash требуют явного --out.")
        return 2

    command = [sys.executable, str(PACKAGERS[os_id])]
    if args.all:
        command.append("--all")
    elif os_id == "hermes":
        command.extend(["--panel", panel])
    # Horizon currently has a single 3.5-inch packager target and does not
    # accept --panel; target validation above still guards OS × board support.
    for option, value in (
        ("--out", args.out), ("--name", args.name),
        ("--flash-mode", args.flash_mode), ("--flash-freq", args.flash_freq),
        ("--flash-size", args.flash_size), ("--boot-app0", args.boot_app0),
    ):
        if value:
            command.extend([option, value])
    for flag in ("force", "no_zip", "no_fs", "unique"):
        enabled = getattr(args, flag)
        if enabled:
            command.append("--" + flag.replace("_", "-"))
    return subprocess.run(command, cwd=ROOT, check=False).returncode


if __name__ == "__main__":
    raise SystemExit(main())

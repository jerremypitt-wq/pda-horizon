#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Unified build entry point for Horizon and Hermes firmware profiles.

Examples:
  py -3.13 tools/build/build.py --os horizon --panel 35
  py -3.13 tools/build/build.py --os hermes --panel 35 --package
  py -3.13 tools/build/build.py --os hermes --all
"""
from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

try:
    from .target_matrix import resolve_target, supported_targets
except ImportError:  # Running as: python tools/build/build.py
    from target_matrix import resolve_target, supported_targets

ROOT = Path(__file__).resolve().parents[2]
RUNNERS = {
    "horizon": ROOT / "tools" / "build" / "horizon_build.py",
    "hermes": ROOT / "tools" / "build" / "hermes_build.py",
}


def choose_os() -> str | None:
    print("\nВыбери ОС:")
    print("  1 — Горизонт")
    print("  2 — Гермес")
    print("  0 — отмена")
    while True:
        try:
            choice = input("Твой выбор: ").strip()
        except (EOFError, KeyboardInterrupt):
            print("\nСборка отменена.")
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
    print(f"\nДоступные панели для {os_id}:")
    for number, target in enumerate(targets, 1):
        print(f"  {number} — {target.display_name}")
    print("  0 — отмена")
    while True:
        try:
            choice = input("Твой выбор: ").strip()
        except (EOFError, KeyboardInterrupt):
            print("\nСборка отменена.")
            return None
        if choice == "0":
            return None
        if choice.isdigit() and 1 <= int(choice) <= len(targets):
            return targets[int(choice) - 1].panel
        print(f"Введи число от 1 до {len(targets)} или 0.")


def run_child(os_id: str, panel: str | None, args) -> int:
    command = [sys.executable, str(RUNNERS[os_id])]
    if os_id == "horizon":
        if panel != "35":
            print("ОШИБКА: текущая сборка Horizon поддерживает только Advance 3.5″.")
            return 2
        if args.no_fs or args.game:
            print("ОШИБКА: --no-fs и --game пока поддерживаются только backend Hermes.")
            return 2
        code = subprocess.run(command, cwd=ROOT, check=False).returncode
        if code != 0 or not args.package:
            return code
        package_command = [
            sys.executable, str(ROOT / "tools" / "build" / "horizon_package.py")
        ]
        for option, value in (
            ("--out", args.out), ("--name", args.name),
            ("--flash-mode", args.flash_mode), ("--flash-freq", args.flash_freq),
            ("--flash-size", args.flash_size), ("--boot-app0", args.boot_app0),
        ):
            if value:
                package_command.extend([option, value])
        if args.force:
            package_command.append("--force")
        if args.no_zip:
            package_command.append("--no-zip")
        return subprocess.run(package_command, cwd=ROOT, check=False).returncode

    if args.all:
        command.append("--all")
    else:
        command.extend(["--panel", panel])
    if args.no_fs:
        command.append("--no-fs")
    if args.game:
        command.extend(["--game", args.game])
    code = subprocess.run(command, cwd=ROOT, check=False).returncode
    if code != 0 or not args.package:
        return code

    package_command = [
        sys.executable, str(ROOT / "tools" / "build" / "hermes_package.py")
    ]
    if args.all:
        package_command.append("--all")
    else:
        package_command.extend(["--panel", panel])
    for option, value in (
        ("--out", args.out), ("--name", args.name),
        ("--flash-mode", args.flash_mode), ("--flash-freq", args.flash_freq),
        ("--flash-size", args.flash_size), ("--boot-app0", args.boot_app0),
    ):
        if value:
            package_command.extend([option, value])
    if args.force:
        package_command.append("--force")
    if args.no_zip:
        package_command.append("--no-zip")
    if args.no_fs:
        package_command.append("--no-fs")
    if args.unique:
        package_command.append("--unique")
    return subprocess.run(package_command, cwd=ROOT, check=False).returncode


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description="Сборка Horizon / Hermes из общей кодовой базы.")
    parser.add_argument("--os", dest="os_id", choices=("horizon", "hermes"))
    parser.add_argument("--panel", choices=("35", "50", "70"))
    parser.add_argument("--all", action="store_true", help="собрать все доступные панели (только Hermes)")
    parser.add_argument("--package", action="store_true", help="после сборки сформировать ZIP-пакет")
    parser.add_argument("--no-fs", action="store_true", help="не собирать LittleFS (только Hermes)")
    parser.add_argument("--game", help="каталог игрового набора карт/точек (только Hermes)")
    parser.add_argument("--out", default="")
    parser.add_argument("--name", default="")
    parser.add_argument("--flash-mode", default="")
    parser.add_argument("--flash-freq", default="")
    parser.add_argument("--flash-size", default="")
    parser.add_argument("--boot-app0", default="")
    parser.add_argument("--force", action="store_true")
    parser.add_argument("--no-zip", action="store_true")
    parser.add_argument("--unique", action="store_true", help="не перезаписывать пакет Hermes")
    args = parser.parse_args(argv)

    os_id = args.os_id or choose_os()
    if os_id is None:
        print("ОС не выбрана. Сборка не запускалась.")
        return 2

    if args.all and (args.panel or os_id != "hermes"):
        print("ОШИБКА: --all доступен только для Hermes и несовместим с --panel.")
        return 2

    panel = args.panel
    if not args.all and panel is None:
        panel = choose_panel(os_id)
    if not args.all and panel is None:
        print("Плата не выбрана. Сборка не запускалась.")
        return 2

    if args.all:
        if os_id != "hermes":
            print("ОШИБКА: --all доступен только для Hermes.")
            return 2
    else:
        try:
            target = resolve_target(os_id, panel)
        except ValueError as exc:
            print(f"ОШИБКА: {exc}")
            return 2
        print(f"\nЦель сборки: {target.display_name}, ОС {target.os_id}.")
        print(f"Рабочее дерево: {target.workspace}; PlatformIO env: {target.pio_env}.")

    package_options = (
        args.out or args.name or args.flash_mode or args.flash_freq
        or args.flash_size or args.boot_app0 or args.force or args.no_zip or args.unique
    )
    if package_options and not args.package:
        print("ОШИБКА: параметры упаковки требуют --package.")
        return 2
    if os_id == "horizon" and (args.no_fs or args.game or args.unique):
        print("ОШИБКА: --no-fs, --game и --unique пока поддерживаются только Hermes.")
        return 2
    if os_id == "hermes" and args.all and args.out:
        print("ОШИБКА: --out нельзя использовать вместе с --all.")
        return 2
    if args.force and args.unique:
        print("ОШИБКА: --force и --unique несовместимы.")
        return 2

    return run_child(os_id, panel, args)


if __name__ == "__main__":
    raise SystemExit(main())

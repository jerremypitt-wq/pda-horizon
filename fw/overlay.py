#!/usr/bin/env python3
"""Оверлей ПДА «Горизонт» поверх дерева прошивки Meshtastic.

Копирование файлов + безопасные патчи FSCommon.h и LVGL - БЕЗ правок
platformio.ini и БЕЗ форка прошивки. Патчи обратимы (.stock-horizon).
Сборка после наложения - стоковым env: pio run -e elecrow-adv-35-tft.

Что копируется (подробности в fw/README.md):
 1. src/horizon/*.h|*.cpp|*.c       -> <fw>/src/horizon/
 2. fw/vendor/**                     -> <fw>/src/horizon/** (NodeStore, с подпапками)
 3. variants/elecrow-adv-35/config.h -> <fw>/src/horizon/config.h (класс панели)
 4. fw/horizon_target_firmware.h      -> <fw>/src/horizon/horizon_target.h (вкус!)
 5. fw/tftSetup_horizon.cpp          -> <fw>/src/graphics/tftSetup.cpp (бекап .stock)
 6. FSCommon.h: не форматировать ФС при сбое монтирования (с бекапом).
 7. variant.h: оставить UART-GPS выключенным (GPS ещё не реализован), с бекапом.
 8. Пул памяти LVGL в установленном device-ui: ограничить 4 МиБ вместо 6 МиБ.
 9. Boot-заливка в установленном device-ui: зелёный -> чёрный (идемпотентно).

Использование (Windows, PowerShell, из клона прошивки на теге v2.8.1):
  pio pkg install -e elecrow-adv-35-tft
  python C:\\path\\to\\pda-horizon\\fw\\overlay.py --fw .
  pio run -e elecrow-adv-35-tft

Откат: overlay.py --fw . --revert
"""
import argparse
import glob
import os
import shutil
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FW_PIN_TAG = "v2.8.1"
DEVICEUI_PIN = "f77bb709cd83449467520d14344308c63690b624"  # device-ui в прошивке v2.8.1
ENV = "elecrow-adv-35-tft"

BOOT_OLD = "color565(0x3D, 0xDA, 0x83)"
BOOT_NEW = "color565(0x00, 0x00, 0x00)"
FS_OLD = b"#define FSBegin() FSCom.begin(true) // format on failure"
FS_SAFE = b"#define FSBegin() FSCom.begin(false) // Horizon: preserve user data on mount failure"
# UART1/GPS на J15 физически свободен после переноса MAX на J13, но GPS
# остаётся выключенным: поддержки в интерфейсе и модели данных пока нет.
GPS_STOCK = b"#define HAS_GPS 1"
GPS_SAFE_OLD = b"#define HAS_GPS 0 // Horizon: GPIO17/18 reserved for MAX17048"
GPS_SAFE = b"#define HAS_GPS 0 // Horizon: GPS not implemented; J15 UART pins are free"
GPS_PINS = (b"#define GPS_RX_PIN 18", b"#define GPS_TX_PIN 17")
# Meshtastic v2.8.1 добавляет FromRadio.region_presets (protobuf tag 19).
# device-ui f77bb70 не обрабатывает его в switch и пишет ERROR на штатный
# ответ конфигурации. Горизонту региональные пресеты из этого пакета не нужны:
# корректно пропускаем сообщение, не меняя протокол и остальные варианты.
FROMRADIO_OLD = b"            case meshtastic_FromRadio_rebooted_tag: {"
FROMRADIO_SAFE = b'''            case meshtastic_FromRadio_region_presets_tag: {
                ILOG_DEBUG("skipping meshtastic_FromRadio_region_presets_tag");
                break;
            }
            case meshtastic_FromRadio_rebooted_tag: {'''
# В стоковом env CrowPanel RAM_SIZE=6144 KiB, но лог 1.15.4 показывает
# доступную кучу PSRAM лишь 5.5 MiB. LVGL 9.3 не проверяет NULL при создании
# TLSF: 6 MiB -> StoreProhibited по адресу 0x8 ещё до загрузки UI/контактов.
# Патчим только установленную зависимость этого env; platformio.ini не трогаем.
LV_MEM_OLD = b"#define LV_MEM_SIZE (RAM_SIZE * 1024U)"
LV_MEM_SAFE = b"#define LV_MEM_SIZE ((RAM_SIZE) > 4096 ? 4096U * 1024U : (RAM_SIZE) * 1024U) /* Horizon: cap PSRAM pool at 4 MiB */"


def lv_conf_path(fw):
    path = os.path.join(fw, ".pio", "libdeps", ENV, "meshtastic-device-ui", "include", "lv_conf.h")
    if not os.path.isfile(path):
        sys.exit("ОШИБКА: нет lv_conf.h для device-ui в .pio/libdeps. "
                 f"Сначала 'pio pkg install -e {ENV}', затем повторить overlay.py; "
                 "сборка без ограничения пула LVGL опасна.")
    return path


def copy_tree(src, dst, dry):
    n = 0
    for root, _, files in os.walk(src):
        for fn in files:
            s = os.path.join(root, fn)
            rel = os.path.relpath(s, src)
            d = os.path.join(dst, rel)
            if not dry:
                os.makedirs(os.path.dirname(d), exist_ok=True)
                shutil.copy2(s, d)
            print(("  [dry] " if dry else "  copy ") + rel)
            n += 1
    return n


def main():
    ap = argparse.ArgumentParser(description="Horizon overlay over meshtastic-firmware tree")
    ap.add_argument("--fw", required=True, help="корень дерева прошивки (клон на теге v2.8.1)")
    ap.add_argument("--revert", action="store_true", help="откатить оверлей")
    ap.add_argument("--dry-run", action="store_true", help="только показать действия")
    ap.add_argument("--force", action="store_true", help="игнорировать несовпадение пина device-ui")
    ap.add_argument("--no-bootpatch", action="store_true", help="не трогать libdeps (boot-заливка)")
    args = ap.parse_args()

    fw = os.path.abspath(args.fw)
    if not os.path.isdir(os.path.join(fw, "src", "graphics")):
        sys.exit(f"ОШИБКА: {fw} не похоже на дерево прошивки (нет src/graphics)")

    horizon_dst = os.path.join(fw, "src", "horizon")
    tft_dst = os.path.join(fw, "src", "graphics", "tftSetup.cpp")
    tft_stock = tft_dst + ".stock"
    fs_header = os.path.join(fw, "src", "FSCommon.h")
    fs_stock = fs_header + ".stock-horizon"
    variant_header = os.path.join(fw, "variants", "esp32s3", "elecrow_panel", "variant.h")
    variant_stock = variant_header + ".stock-horizon"

    if args.revert:
        lv_path = os.path.join(fw, ".pio", "libdeps", ENV, "meshtastic-device-ui", "include", "lv_conf.h")
        lv_stock = lv_path + ".stock-horizon"
        if os.path.isfile(lv_path) and not os.path.isfile(lv_stock):
            with open(lv_path, "rb") as f:
                if LV_MEM_SAFE in f.read():
                    sys.exit("ОШИБКА: lv_conf.h изменён, но нет backup .stock-horizon; проверьте вручную")
        fromradio_paths = glob.glob(os.path.join(fw, ".pio", "libdeps", ENV, "*",
                                                  "source", "graphics", "common", "ViewController.cpp"))
        for path in fromradio_paths:
            stock = path + ".stock-horizon"
            if os.path.isfile(path) and not os.path.isfile(stock):
                with open(path, "rb") as f:
                    if FROMRADIO_SAFE in f.read():
                        sys.exit("ОШИБКА: ViewController.cpp изменён, но нет backup .stock-horizon; проверьте вручную")
            if os.path.isfile(stock):
                if not os.path.isfile(path):
                    sys.exit("ОШИБКА: нет ViewController.cpp для восстановления FromRadio")
                if not args.dry_run:
                    shutil.copy2(stock, path)
                    os.remove(stock)
                print("  revert ViewController.cpp (FromRadio.region_presets)")
        if os.path.isfile(lv_stock):
            if not args.dry_run:
                shutil.copy2(lv_stock, lv_path)
                os.remove(lv_stock)
            print("  revert device-ui/include/lv_conf.h (пул LVGL штатный)")
        if os.path.isfile(tft_stock):
            if not args.dry_run:
                shutil.copy2(tft_stock, tft_dst)
                os.remove(tft_stock)
            print("  revert src/graphics/tftSetup.cpp из .stock")
        else:
            print("  нет tftSetup.cpp.stock - клей не откатываю")
        if os.path.isfile(fs_stock):
            if not args.dry_run:
                shutil.copy2(fs_stock, fs_header)
                os.remove(fs_stock)
            print("  revert src/FSCommon.h из .stock-horizon")
        if os.path.isfile(variant_stock):
            if not args.dry_run:
                shutil.copy2(variant_stock, variant_header)
                os.remove(variant_stock)
            print("  revert variant.h (GPS штатный)")
        if os.path.isdir(horizon_dst):
            if not args.dry_run:
                shutil.rmtree(horizon_dst)
            print("  удалён src/horizon")
        print("Готово. Пул LVGL восстановлен; boot-патч в .pio/libdeps не откатывается.")
        return

    # Проверка пина device-ui: наши #ifdef заточены под апстрим f77bb70.
    ini = os.path.join(fw, "platformio.ini")
    try:
        with open(ini, encoding="utf-8") as f:
            ini_txt = f.read()
    except OSError:
        ini_txt = ""
    if DEVICEUI_PIN not in ini_txt:
        msg = (f"ВНИМАНИЕ: в {ini} нет пина device-ui {DEVICEUI_PIN[:7]} "
               f"(ожидалась прошивка {FW_PIN_TAG}). Порт заточен под этот апстрим.")
        if args.force:
            print(msg + " Продолжаю по --force.")
        else:
            sys.exit("ОШИБКА: " + msg + " Проверьте тег либо добавьте --force.")

    # Проверить совместимость с зафиксированным тегом ДО копирования оверлея.
    try:
        with open(fs_header, "rb") as f:
            fs_text = f.read()
    except OSError as e:
        sys.exit(f"ОШИБКА: не найден {fs_header}: {e}")
    if FS_OLD not in fs_text and FS_SAFE not in fs_text:
        sys.exit("ОШИБКА: FSCommon.h изменён; не рискуем подменить логику ФС")
    try:
        with open(variant_header, "rb") as f:
            variant_text = f.read()
    except OSError as e:
        sys.exit(f"ОШИБКА: не найден variant.h CrowPanel: {e}")
    if (sum(variant_text.count(v) for v in (GPS_STOCK, GPS_SAFE_OLD, GPS_SAFE)) != 1 or any(
        variant_text.count(pin) != 1 for pin in GPS_PINS
    )):
        sys.exit("ОШИБКА: схема GPS CrowPanel изменилась; проверьте GPIO17/18 перед сборкой")
    if (GPS_SAFE_OLD in variant_text or GPS_SAFE in variant_text) and not os.path.isfile(variant_stock):
        sys.exit("ОШИБКА: GPS уже отключён, но нет backup variant.h.stock-horizon; проверьте вручную")
    # Если зависимость не установлена или отличается от закреплённой версии,
    # остановиться ДО копирования: иначе соберётся снова аварийный пул 6 МиБ.
    lv_header = lv_conf_path(fw)
    lv_stock = lv_header + ".stock-horizon"
    with open(lv_header, "rb") as f:
        lv_text = f.read()
    if lv_text.count(LV_MEM_OLD) == 1 and LV_MEM_SAFE not in lv_text:
        if os.path.isfile(lv_stock):
            with open(lv_stock, "rb") as f:
                if LV_MEM_OLD not in f.read():
                    sys.exit("ОШИБКА: резервная копия lv_conf.h отличается от стока")
    elif lv_text.count(LV_MEM_SAFE) == 1 and LV_MEM_OLD not in lv_text:
        if not os.path.isfile(lv_stock):
            sys.exit("ОШИБКА: пул LVGL уже изменён, но нет backup lv_conf.h.stock-horizon")
        with open(lv_stock, "rb") as f:
            if f.read().count(LV_MEM_OLD) != 1:
                sys.exit("ОШИБКА: резервная копия lv_conf.h отличается от стока")
    else:
        sys.exit("ОШИБКА: lv_conf.h изменён; не рискуем собирать без ограничения пула LVGL")

    total = 0
    print("1) src/horizon -> src/horizon:")
    total += copy_tree(os.path.join(REPO, "src", "horizon"), horizon_dst, args.dry_run)
    print("2) fw/vendor -> src/horizon (NodeStore):")
    total += copy_tree(os.path.join(REPO, "fw", "vendor"), horizon_dst, args.dry_run)
    print("3) config.h (класс панели LGFX_ELECROW_ADV_35):")
    if not args.dry_run:
        shutil.copy2(os.path.join(REPO, "variants", "elecrow-adv-35", "config.h"),
                     os.path.join(horizon_dst, "config.h"))
    print("  copy config.h")
    total += 1
    print("4) вкус прошивки (HORIZON_PACKET_LINK):")
    if not args.dry_run:
        shutil.copy2(os.path.join(REPO, "fw", "horizon_target_firmware.h"),
                     os.path.join(horizon_dst, "horizon_target.h"))
    print("  copy horizon_target.h (firmware)")
    total += 1
    print("5) клей tftSetup:")
    glue = os.path.join(REPO, "fw", "tftSetup_horizon.cpp")
    need_backup = os.path.isfile(tft_dst) and not os.path.isfile(tft_stock)
    if need_backup and not args.dry_run:
        with open(tft_dst, "rb") as f:
            cur = f.read()
        with open(glue, "rb") as f:
            new = f.read()
        if cur != new:
            shutil.copy2(tft_dst, tft_stock)
            print("  backup tftSetup.cpp.stock")
        else:
            print("  клей уже на месте, бекап не нужен")
    elif os.path.isfile(tft_stock):
        print("  бекап .stock уже есть")
    if not args.dry_run:
        shutil.copy2(glue, tft_dst)
    print("  copy tftSetup.cpp (glue)")
    total += 1

    print("6) Безопасное монтирование файловой системы (FSCommon.h):")
    if FS_OLD in fs_text:
        if not args.dry_run:
            if not os.path.isfile(fs_stock):
                shutil.copy2(fs_header, fs_stock)
            with open(fs_header, "wb") as f:
                f.write(fs_text.replace(FS_OLD, FS_SAFE))
        print("  patched FSBegin(false), сохранён оригинал .stock-horizon")
    else:
        print("  уже безопасно (FSBegin(false))")
    total += 1

    print("7) GPS-UART на J15 выключен (GPS ещё не реализован):")
    if GPS_STOCK in variant_text or GPS_SAFE_OLD in variant_text:
        if not args.dry_run:
            if not os.path.isfile(variant_stock):
                shutil.copy2(variant_header, variant_stock)
            with open(variant_header, "wb") as f:
                f.write(variant_text.replace(GPS_STOCK if GPS_STOCK in variant_text else GPS_SAFE_OLD, GPS_SAFE))
        print("  patched variant.h (HAS_GPS=0), оригинал .stock-horizon")
    else:
        print("  уже выключен (HAS_GPS=0)")
    total += 1

    print("8) Пул LVGL: не больше 4 МиБ в PSRAM (вместо 6 МиБ):")
    if LV_MEM_OLD in lv_text:
        if not args.dry_run:
            if not os.path.isfile(lv_stock):
                shutil.copy2(lv_header, lv_stock)
            with open(lv_header, "wb") as f:
                f.write(lv_text.replace(LV_MEM_OLD, LV_MEM_SAFE))
        print("  patched device-ui/include/lv_conf.h, сохранён .stock-horizon")
    else:
        print("  уже ограничен 4 МиБ")
    total += 1

    if not args.no_bootpatch:
        print("9) boot-заливка в установленном device-ui:")
        cands = glob.glob(os.path.join(fw, ".pio", "libdeps", ENV, "*", "include", "graphics",
                                       "driver", "LGFXDriver.h"))
        if not cands:
            print("  ПРОПУСК: libdeps не установлены. Сначала "
                  f"'pio pkg install -e {ENV}', затем повторить overlay.py.")
        for path in cands:
            with open(path, encoding="utf-8") as f:
                s = f.read()
            if BOOT_OLD in s:
                if not args.dry_run:
                    with open(path, "w", encoding="utf-8", newline="") as f:
                        f.write(s.replace(BOOT_OLD, BOOT_NEW))
                print(f"  patched {path}")
            else:
                print(f"  уже чёрный: {path}")

    print("10) FromRadio.region_presets (Meshtastic protobuf tag 19):")
    fromradio_paths = glob.glob(os.path.join(fw, ".pio", "libdeps", ENV, "*",
                                              "source", "graphics", "common", "ViewController.cpp"))
    if len(fromradio_paths) != 1:
        sys.exit("ОШИБКА: ожидался ровно один ViewController.cpp device-ui "
                 f"в .pio/libdeps/{ENV}, найдено: {len(fromradio_paths)}")
    fromradio_path = fromradio_paths[0]
    fromradio_stock = fromradio_path + ".stock-horizon"
    with open(fromradio_path, "rb") as f:
        fromradio_text = f.read()
    if FROMRADIO_OLD in fromradio_text and FROMRADIO_SAFE not in fromradio_text:
        if os.path.isfile(fromradio_stock):
            with open(fromradio_stock, "rb") as f:
                if FROMRADIO_OLD not in f.read():
                    sys.exit("ОШИБКА: резервная копия ViewController.cpp отличается от стока")
        if not args.dry_run and not os.path.isfile(fromradio_stock):
            shutil.copy2(fromradio_path, fromradio_stock)
        if not args.dry_run:
            with open(fromradio_path, "wb") as f:
                f.write(fromradio_text.replace(FROMRADIO_OLD, FROMRADIO_SAFE))
        print("  пропуск region_presets без ERROR; сохранён .stock-horizon")
    elif FROMRADIO_SAFE in fromradio_text and FROMRADIO_OLD not in fromradio_text:
        if not os.path.isfile(fromradio_stock):
            sys.exit("ОШИБКА: ViewController.cpp уже пропатчен, но нет backup .stock-horizon")
        with open(fromradio_stock, "rb") as f:
            if FROMRADIO_OLD not in f.read():
                sys.exit("ОШИБКА: резервная копия ViewController.cpp отличается от стока")
        print("  уже пропатчен (идемпотентно)")
    else:
        sys.exit("ОШИБКА: структура switch FromRadio изменилась; не патчу ViewController.cpp")

    print(f"Готово: {total} файлов. Дальше: pio run -e {ENV}")


if __name__ == "__main__":
    main()

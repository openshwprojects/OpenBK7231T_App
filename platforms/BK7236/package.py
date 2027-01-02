"""Build the BK7236 QIO image and its Tuya-compatible PCZL OTA package."""

import argparse
import csv
import hashlib
import lzma
from pathlib import Path
import struct
import urllib.request
import zlib


SECTOR_SIZE = 4096
APP_START = 0x11000
LOADER_COMMIT = "2e265abc432de65c15010f13aeda45365898e274"
LOADER_URL = (
    f"https://raw.githubusercontent.com/tuya/TuyaOpen-T3/{LOADER_COMMIT}/"
    "t3_os/armino/components/bk_libs/bk7236/bootloader/normal_bootloader/bootloader.bin"
)
LOADER_SOURCE_SHA256 = "96a17c954dd98ac58e431e47284f516c4aec98cc1fc2710969cc146443be8be9"
LOADER_IMAGE_SHA256 = "a5479d88bba60cec437d0243e198ee22a1c623c262dbf0b2d37ce4306e811d63"
# The generated SDK partition table is part of the supported Tuya flash layout.
# Entries are physical offset, size in KiB, executable flag and writable flag.
# LittleFS starts beyond the factory app reservations. OTA staging ends at
# the stock loader's two manager sectors; EasyFlash has its own range so SDK
# settings writes cannot overwrite the OTA handoff or factory RF/net data.
FLASH_LAYOUT = {
    "primary_bootloader": (0, 68, True, False),
    "primary_cpu0_app": (APP_START, 2244, True, False),
    "obk_lfs": (0x275000, 64, False, True),
    "ota": (0x285000, 1288, False, True),
    "ota_manager": (0x3C7000, 8, False, True),
    "usr_config": (0x3C9000, 188, False, False),
    "obk_config": (0x3F8000, 8, False, True),
    "easyflash": (0x3FA000, 8, False, True),
    "sys_rf": (0x3FE000, 4, False, True),
    "sys_net": (0x3FF000, 4, False, True),
}


def pad(data, alignment):
    return data + b"\xff" * (-len(data) % alignment)


def flash_frame(block):
    crc = 0xFFFF
    for byte in block:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ (0x8005 if crc & 0x8000 else 0)) & 0xFFFF
    return block + crc.to_bytes(2, "big")


def fal_record(name, backend, offset, size):
    record = struct.pack("<I24s24sII", 0x45503130, name, backend, offset, size)
    return record + struct.pack("<I", zlib.crc32(record))


def make_loader(source):
    if hashlib.sha256(source).hexdigest() != LOADER_SOURCE_SHA256:
        raise ValueError("TuyaOpen-T3 bootloader does not match the pinned source")
    # The public image contains the split-app table. Append the single-app table
    # present on the Tuya hardware that this image is intended to match.
    source += fal_record(b"bootloader", b"beken_onchip_crc", 0, APP_START)
    source += fal_record(b"app", b"beken_onchip_crc", APP_START, 0x242000)
    source += fal_record(b"download", b"beken_onchip", 0x253000, 0x187000)
    source = pad(source, APP_START // 34 * 32)
    image = b"".join(flash_frame(source[i:i + 32]) for i in range(0, len(source), 32))
    if hashlib.sha256(image).hexdigest() != LOADER_IMAGE_SHA256:
        raise ValueError("Generated bootloader does not match the supported Tuya layout")
    return image


# The factory loader consumes PCZL with an XZ/LZMA2 payload. The pinned
# Armino SDK packages RBL, so wrap its raw app in the factory OTA format.
def make_ota(app):
    payload = lzma.compress(
        app, format=lzma.FORMAT_XZ, check=lzma.CHECK_CRC32,
        filters=[{
            "id": lzma.FILTER_LZMA2, "dict_size": 4096, "mode": lzma.MODE_NORMAL,
            "nice_len": 273, "lc": 3, "lp": 0, "pb": 2, "mf": lzma.MF_BT4, "depth": 0,
        }],
    )
    crc = zlib.crc32(app)
    header = struct.pack(
        "<12IBBH3I", 0x004D4D4D, 0x4C5A4350, crc, crc, len(app), len(app),
        64, 0, len(payload), zlib.crc32(payload), 0, 4096, 0, 0, 2, 0, 0, 0,
    )
    return header + payload


def validate_layout(build_dir):
    expected = {
        name: (offset, f"{size}K", str(execute), "True", str(write))
        for name, (offset, size, execute, write) in FLASH_LAYOUT.items()
    }
    with (build_dir / "partitions" / "partitions.csv").open(newline="") as config:
        for row in csv.DictReader(config):
            name = row["Name"]
            actual = (int(row["Offset"], 16), row["Size"], row["Execute"], row["Read"], row["Write"])
            if actual != expected.pop(name, None):
                raise ValueError(f"Partition {name} is incompatible with the supported Tuya layout")
    if expected:
        raise ValueError(f"Missing BK7236 partitions: {', '.join(expected)}")


def package(build_dir, output, version, loader_source):
    validate_layout(build_dir)
    app_start, app_size_kib, _, _ = FLASH_LAYOUT["primary_cpu0_app"]
    ota_size_kib = FLASH_LAYOUT["ota"][1]

    raw_app = (build_dir / "bk7236" / "app.bin").read_bytes()
    if not raw_app:
        raise ValueError("SDK app image is empty")
    raw_app = pad(raw_app, 32)
    sdk_image = (build_dir / "package" / "all-app.bin").read_bytes()
    frame_size = len(raw_app) // 32 * 34
    framed_app = sdk_image[app_start:app_start + frame_size]
    for offset in range(0, len(raw_app), 32):
        frame_offset = offset // 32 * 34
        if framed_app[frame_offset:frame_offset + 34] != flash_frame(raw_app[offset:offset + 32]):
            raise ValueError("SDK image does not match the raw app and its expected CRC framing")
    if any(byte != 255 for byte in sdk_image[app_start + frame_size:]):
        raise ValueError("SDK image has unexpected data after the app")
    framed_app = pad(framed_app, SECTOR_SIZE)
    ota = make_ota(raw_app)
    if len(framed_app) > app_size_kib * 1024 or len(pad(ota, SECTOR_SIZE)) > ota_size_kib * 1024:
        raise ValueError("App image or OTA package exceeds its partition")

    loader = make_loader(loader_source)
    output.mkdir(parents=True, exist_ok=True)
    for filename, data in (
        (f"OpenBK7236_QIO_{version}.bin", loader + framed_app),
        (f"OpenBK7236_{version}_PCZL.bin", ota),
    ):
        path = output / filename
        path.write_bytes(data)
        print(f"{path} ({len(data)} bytes)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--loader", type=Path, help="Local copy of the pinned TuyaOpen-T3 binary")
    args = parser.parse_args()
    if args.loader:
        loader = args.loader.read_bytes()
    else:
        with urllib.request.urlopen(LOADER_URL, timeout=30) as response:
            loader = response.read()
    package(args.build_dir, args.output, args.version, loader)


if __name__ == "__main__":
    main()

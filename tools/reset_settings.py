"""Reset Aquarea Panel preferences while retaining the S3's Wi-Fi credentials."""
import argparse
import os
from pathlib import Path
import string
import sys

import esptool
from serial.tools import list_ports

ROOT = Path(__file__).resolve().parents[1]
COMPONENTS = Path(os.environ["IDF_PATH"]) / "components"
sys.path.insert(0, str(COMPONENTS / "partition_table"))
sys.path.insert(0, str(COMPONENTS / "nvs_flash/nvs_partition_tool"))
import gen_esp32part
from nvs_parser import NVS_Partition, nvs_const

PAGE = nvs_const.page_size
TABLE_OFFSET = 0x8000


def require(condition, message):
    if not condition:
        raise ValueError(message)


def panel_entries(image):
    """Use the IDF v2 parser, rejecting ambiguous pages and incomplete entries."""
    records = []
    for page in NVS_Partition("nvs", bytearray(image)).pages:
        if page.is_empty:
            require(image[page.start_address:page.start_address + PAGE] == b"\xff" * PAGE,
                    "Partially erased NVS page.")
            continue
        header = page.header
        require(header["status"] in ("Active", "Full") and header["version"] == 2 and
                header["crc"]["original"] == header["crc"]["computed"], "Invalid NVS page.")
        written = 0
        for item in page.entries:
            if item.state in ("Empty", "Erased"):
                continue
            meta = item.metadata
            crc = meta["crc"]
            require(item.state == "Written" and meta["span"] == 1 + len(item.children)
                    and all(child.state == "Written" for child in item.children)
                    and crc["original"] == crc["computed"], "Invalid NVS entry.")
            if item.children:
                require(crc["data_original"] == crc["data_computed"], "Invalid NVS data CRC.")
            written += meta["span"]
            records.append((page.start_address, item))
        # An old, erased record can contain a stale span. Never let it hide a live slot.
        bitmap = int.from_bytes(page.raw_entry_state_bitmap, "little")
        require(written == sum(((bitmap >> (2 * i)) & 3) == 2 for i in range(126)),
                "Inconsistent NVS entry bitmap.")
    ids = [e.raw[24] for _, e in records if e.metadata["namespace"] == 0
           and e.key == "panel_settings" and e.metadata["type"] == "uint8_t"]
    require(len(ids) == 1 and 0 < ids[0] < 255, "Missing or ambiguous panel_settings namespace.")
    return [(base, e) for base, e in records if e.metadata["namespace"] == ids[0]]


def wifi_blob(entries):
    """Check the same two fixed-width fields as main/panel_wifi.c."""
    wifi = [e for _, e in entries if e.key == "wifi"]
    indexes = [e for e in wifi if e.metadata["type"] == "blob_index"]
    require(len(indexes) == 1, "Missing or ambiguous Wi-Fi blob.")
    info = indexes[0].data
    chunks = [e for e in wifi if e.metadata["type"] == "blob_data"]
    require(len(chunks) == info["chunk_count"] == len(wifi) - 1 and info["size"] == 98,
            "Unsupported Wi-Fi record.")
    chunks.sort(key=lambda e: e.metadata["chunk_index"])
    data = bytearray()
    for i, chunk in enumerate(chunks):
        require(chunk.metadata["chunk_index"] == info["chunk_start"] + i, "Missing Wi-Fi chunk.")
        data.extend(b"".join(child.raw for child in chunk.children)[:chunk.data["size"]])
    require(len(data) == 98 and not data[32] and not data[97], "Incomplete Wi-Fi record.")
    ssid = data[:33].split(b"\0", 1)[0]
    password = data[33:].split(b"\0", 1)[0]
    require(ssid and b"\r" not in ssid and b"\n" not in ssid and
            (8 <= len(password) <= 63 or
             (len(password) == 64 and all(chr(c) in string.hexdigits for c in password))),
            "No valid saved Wi-Fi network.")
    return data


def reset_image(image):
    entries = panel_entries(image)
    original_wifi = wifi_blob(entries)
    result = bytearray(image)
    keys = set()
    for base, item in entries:
        if item.key == "wifi":
            continue
        require(item.metadata["type"] == "string" and item.key and item.key.isidentifier(),
                "Unexpected panel setting format.")
        keys.add(item.key)
        # IDF v2: two bits per slot, Written (10) -> Erased (00).
        # The bitmap is outside the header CRC. Clear the payload as well.
        for slot in [item, *item.children]:
            result[base + 32 + slot.index // 4] &= ~(3 << (2 * (slot.index % 4)))
            start = base + 64 + slot.index * 32
            result[start:start + 32] = b"\xff" * 32
    remaining = panel_entries(result)
    require(all(e.key == "wifi" for _, e in remaining) and wifi_blob(remaining) == original_wifi,
            "Reset image failed validation.")
    return bytes(result), sorted(keys)


def reset_device(esp, dry_run):
    gen_esp32part.offset_part_table = TABLE_OFFSET
    table = gen_esp32part.PartitionTable.from_csv((ROOT / "targets/s3/partitions.csv").read_text())
    expected = table.to_binary()
    require(esptool.read_flash(esp, TABLE_OFFSET, len(expected), no_progress=True) == expected,
            "Device partition table does not match the Aquarea Panel S3 profile.")
    nvs = table.find_by_name("nvs")
    original = esptool.read_flash(esp, nvs.offset, nvs.size, no_progress=True)
    require(len(original) == nvs.size, "Incomplete NVS read.")
    updated, keys = reset_image(original)
    print("Panel keys to reset:", ", ".join(keys) or "none")
    if dry_run or not keys:
        print("No changes written.")
        return
    pages = [(nvs.offset + pos, updated[pos:pos + PAGE]) for pos in range(0, nvs.size, PAGE)
             if updated[pos:pos + PAGE] != original[pos:pos + PAGE]]
    print("Writing changed NVS pages. Keep USB connected.")
    esptool.write_flash(esp, pages)
    require(esptool.read_flash(esp, nvs.offset, nvs.size, no_progress=True) == updated,
            "NVS verification failed.")
    print("Settings reset. Wi-Fi preserved and verified.")


def main():
    parser = argparse.ArgumentParser(description=__doc__, prog="tools/reset-settings.sh")
    parser.add_argument("profile", choices=["s3"])
    parser.add_argument("--keep-wifi", required=True, action="store_true", help="keep the saved Wi-Fi network")
    parser.add_argument("--port", help="USB serial port (default: single USB serial device)")
    parser.add_argument("--dry-run", action="store_true", help="read and restart without writing")
    args = parser.parse_args()
    port = args.port
    if not port:
        ports = [p.device for p in list_ports.comports() if p.vid is not None]
        require(len(ports) == 1, "Cannot select a unique USB device. Specify --port.")
        port = ports[0]
    print(f"Connecting to {port}. The device will restart.")
    with esptool.detect_chip(port) as chip:
        try:
            require(chip.CHIP_NAME == "ESP32-S3", "Expected an ESP32-S3.")
            require(not chip.get_flash_encryption_enabled(), "Encrypted flash is not supported.")
            esp = esptool.run_stub(chip)
            esptool.attach_flash(esp)
            reset_device(esp, args.dry_run)
        finally:
            esptool.reset_chip(chip)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, esptool.FatalError) as error:
        sys.exit(f"Reset failed: {error}")

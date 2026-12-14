"""Use IDF-generated NVS images and a simulated USB connection. No board required."""
import contextlib
import io
import os
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import patch, MagicMock

ROOT = Path(__file__).resolve().parents[1]
if __name__ == "__main__" and not os.getenv("IDF_PATH"):
    sys.exit(subprocess.call(["bash", "-c", 'source "$1/export.sh" >/dev/null && exec python "$2"',
                             "test", str(ROOT.parent / "esp-idf"), __file__]))
sys.path.insert(0, str(ROOT / "tools"))
import reset_settings as reset
from esp_idf_nvs_partition_gen import nvs_partition_gen as gen

WIFI = b"Test network".ljust(33, b"\0") + b"test-only-password".ljust(65, b"\0")


def fixture(wifi=WIFI, extra=0):
    output = io.BytesIO()
    db = gen.nvs_open(output, 0x5000, gen.Page.VERSION2)
    db.write_namespace("unrelated")
    db.write_entry("mqtt", "other namespace", "string")
    db.write_namespace("panel_settings")
    db.write_entry("mqtt", "external broker.local:1883", "string")
    if wifi:
        db.write_entry("wifi", wifi, "binary")
    db.write_entry("heishamon", "heat.local", "string")
    db.write_entry("ble_share", "001122334455", "string")
    for index in range(extra):
        db.write_entry(f"pref_{index}", "x" * 100, "string")
    gen.nvs_close(db)
    return output.getvalue()


class ResetTest(unittest.TestCase):
    def setUp(self):
        reset.gen_esp32part.offset_part_table = reset.TABLE_OFFSET
        self.table = reset.gen_esp32part.PartitionTable.from_csv(
            (ROOT / "targets/s3/partitions.csv").read_text()).to_binary()
        self.image = fixture()

    def test_selective_reset(self):
        result, keys = reset.reset_image(self.image)
        self.assertEqual(keys, ["ble_share", "heishamon", "mqtt"])
        self.assertEqual(reset.wifi_blob(reset.panel_entries(result)), WIFI)
        self.assertIn(b"other namespace", result)
        self.assertNotIn(b"broker.local", result)
        self.assertNotIn(b"heat.local", result)
        self.assertEqual(reset.reset_image(result), (result, []))

    def test_reject_invalid_images(self):
        for image in [fixture(None), fixture(b"bad"), fixture(bytes(98)),
                      self.image.replace(b"Test network", b"Corrupt data")]:
            with self.assertRaises(ValueError):
                reset.reset_image(image)

    def simulate(self, *args, table=None, verify=True):
        self.writes = []
        self.flash = bytearray(self.image)
        chip = MagicMock(CHIP_NAME="ESP32-S3")
        chip.get_flash_encryption_enabled.return_value = False
        chip.__enter__.return_value = chip

        def read(esp, offset, length, **kwargs):
            if offset == reset.TABLE_OFFSET:
                return self.table if table is None else table
            self.assertEqual((offset, length), (0x9000, 0x6000))
            return bytes(self.flash)

        def write(esp, pages):
            for offset, page in pages:
                self.assertEqual(len(page), 4096)
                self.assertIn(offset, range(0x9000, 0xf000, 4096))
                self.writes.append(offset)
                if verify:
                    self.flash[offset - 0x9000:offset - 0x9000 + len(page)] = page

        output = io.StringIO()
        with patch.object(reset, "esptool") as tool, contextlib.redirect_stdout(output), \
             patch.object(sys, "argv", ["reset", "s3", "--keep-wifi", "--port", "mock", *args]):
            tool.detect_chip.return_value = chip
            tool.read_flash.side_effect = read
            tool.write_flash.side_effect = write
            try:
                reset.main()
            finally:
                tool.reset_chip.assert_called_once_with(chip)
                self.assertNotIn("test-only-password", output.getvalue())
                self.assertNotIn("Test network", output.getvalue())

    def test_restart_and_verify(self):
        self.simulate("--dry-run")
        self.assertEqual(self.writes, [])
        self.simulate()
        self.assertEqual(self.writes, [0x9000])
        self.assertEqual(self.flash, reset.reset_image(self.image)[0])
        with self.assertRaisesRegex(ValueError, "verification failed"):
            self.simulate(verify=False)

    def test_multiple_pages(self):
        self.image = fixture(extra=55)
        self.simulate()
        self.assertGreater(len(self.writes), 1)
        self.assertEqual(self.flash, reset.reset_image(self.image)[0])
        self.assertEqual(reset.reset_image(self.flash)[1], [])

    def test_wrong_table_or_missing_wifi_never_writes(self):
        with self.assertRaisesRegex(ValueError, "partition table"):
            self.simulate(table=b"wrong")
        self.assertEqual(self.writes, [])
        self.image = fixture(None)
        with self.assertRaisesRegex(ValueError, "Wi-Fi"):
            self.simulate()
        self.assertEqual(self.writes, [])


if __name__ == "__main__":
    unittest.main()

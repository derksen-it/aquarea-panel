"""Exercise the shell deployment with simulated panel status and upload commands."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class DeployTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.config = self.root / "Projects/etc/aquarea-panel/s3"
        self.config.parent.mkdir(parents=True)
        self.config.write_text("192.0.2.1\n")
        tools = self.root / "tools"
        tools.mkdir()
        self.script = tools / "deploy-s3.sh"
        shutil.copy2(ROOT / "tools/deploy-s3.sh", self.script)
        self.environment = dict(os.environ, HOME=str(self.root), PATH=f"{tools}:{os.environ['PATH']}")
        self.uploads = self.root / "uploads"
        self.before = dict(firmware="aquarea_panel_s3.bin", slot="ota_0", ready=True)
        for path, body in [
            (tools / "curl", '''test "${!#}" = http://192.0.2.1/api/status || exit 1
head -1 replies
tail -n +2 replies > remaining && mv remaining replies'''),
            (tools / "sleep", "exit 0"),
            (tools / "upload.sh", 'echo "$@" >> uploads; exit "${UPLOAD_RESULT:-0}"'),
        ]:
            path.write_text("#!/usr/bin/env bash\n" + body + "\n")
            path.chmod(0o755)

    def deploy(self, *statuses):
        (self.root / "replies").write_text("".join(json.dumps(s) + "\n" for s in statuses))
        return subprocess.run([self.script], cwd="/tmp", env=self.environment,
                              capture_output=True, text=True, timeout=5)

    def test_wait_for_new_confirmed_slot(self):
        result = self.deploy(self.before, None, self.before, dict(self.before, slot="ota_1", ready=False),
                             dict(self.before, slot="ota_1"))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("confirmed on ota_1", result.stdout)
        self.assertEqual(self.uploads.read_text(), "s3 192.0.2.1\n")

    def test_wrong_device_or_unready(self):
        for info in (dict(self.before, firmware="aquarea_panel.bin"), dict(self.before, ready=False)):
            self.assertNotEqual(self.deploy(info).returncode, 0)
        self.assertFalse(self.uploads.exists())

    def test_upload_error_is_not_retried(self):
        self.environment["UPLOAD_RESULT"] = "42"
        self.assertEqual(self.deploy(self.before).returncode, 42)
        self.assertEqual(self.uploads.read_text(), "s3 192.0.2.1\n")

    def test_rollback_fails_without_second_upload(self):
        self.script.write_text(self.script.read_text().replace("SECONDS + 120", "SECONDS + 0"))
        result = self.deploy(self.before, self.before)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("not confirmed", result.stderr)
        self.assertEqual(self.uploads.read_text(), "s3 192.0.2.1\n")

    def test_config(self):
        self.config.unlink()
        self.assertNotEqual(self.deploy(self.before).returncode, 0)
        for text in ("", "192.0.2.1\n192.0.2.2", "http://host", "192.0.2.999"):
            self.config.write_text(text)
            self.assertIn("Expected one S3 IPv4", self.deploy(self.before).stderr)
        self.assertFalse(self.uploads.exists())


if __name__ == "__main__":
    unittest.main()

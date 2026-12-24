import pathlib
import subprocess
import sys
import tempfile
import unittest

SCRIPT = pathlib.Path(__file__).resolve().parents[1] / "script/package_checksums.py"


class PackageChecksumsTest(unittest.TestCase):
    def test_verify_and_detect_changed_missing_extra_package(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = pathlib.Path(tmp)
            zip_file = base / "QHotReload-test.zip"
            exe_file = base / "QHotReload-test.exe"
            zip_file.write_bytes(b"zip payload")
            exe_file.write_bytes(b"exe payload")
            (base / "debug.log").write_text("diagnosis")

            def run(mode, expected_code):
                process = subprocess.run([sys.executable, str(SCRIPT), mode, tmp],
                                         capture_output=True, text=True)
                self.assertEqual(process.returncode, expected_code, process.stderr)

            run("generate", 0)
            run("verify", 0)
            zip_file.write_bytes(b"tampered payload")
            run("verify", 1)
            zip_file.write_bytes(b"zip payload")
            run("verify", 0)
            exe_file.unlink()
            run("verify", 1)
            exe_file.write_bytes(b"exe payload")
            (base / "unexpected.zip").write_bytes(b"extra")
            run("verify", 1)


if __name__ == "__main__":
    unittest.main()

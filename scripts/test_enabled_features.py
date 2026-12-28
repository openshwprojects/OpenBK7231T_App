"""Host-side regression tests for the enabled features generator.

These validate compiler probes and CI artifact handling independently
of the firmware simulator tests in src/selftest.
"""

import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from enabled_features import FEATURES, SOURCE, builds, collect, instrument, load, parse_log, read_build_log, render, render_matrix, snapshot_matches


def record(names="Example", bits="1" * len(FEATURES)):
    return f"note: OBK_CATALOGUE[{names},|{bits}]END"


class CatalogueTests(unittest.TestCase):
    def test_source_coverage(self):
        source = SOURCE.read_text(encoding="utf-8")
        instrument(source)
        config = Path("src/obk_config.h").read_text(encoding="utf-8")
        flags = set(re.findall(r"^\s*#define\s+(ENABLE_DRIVER_\w+)", config, re.M))
        guards = set(re.findall(r"\bENABLE_DRIVER_\w+", source.split("g_drivers[] = {")[1].split("\n};")[0]))
        self.assertEqual(flags - guards - set(FEATURES.values()), set())

    def test_unknown_table_forms_are_rejected(self):
        source = SOURCE.read_text(encoding="utf-8")
        with self.assertRaises(ValueError):
            instrument(source.replace('{ "TuyaMCU",', '{ NAME_MACRO,'))
        with self.assertRaises(ValueError):
            instrument(source.replace('{ "TuyaMCU",', 'EXTRA_ROW()\n\t{ "TuyaMCU",'))
        with self.assertRaises(ValueError):
            instrument(instrument(source))

    @unittest.skipUnless(shutil.which(os.environ.get("CC", "gcc")), "requires a C compiler")
    def test_compiler_selects_the_actual_registrations(self):
        # Use the real initializer and guards, stubbing the fields after each driver name.
        source = SOURCE.read_text(encoding="utf-8")
        table = source[source.index("static driver_t g_drivers"):source.index("static const int g_numDrivers")]
        fields = re.findall(r"^\s*(\w+)\s*,", table, re.M)
        prefix = 'typedef struct {const char *name; int fields[8];} driver_t;\n'
        prefix += "".join(f"#define {field} 0\n" for field in sorted(set(fields)))
        prefix += '#include "src/obk_config.h"\n'
        for flags in (["PLATFORM_BEKEN", "PLATFORM_BK7231N", "OBK_VARIANT=3"],
                      ["PLATFORM_ESPIDF", "OBK_VARIANT=10", "ENABLE_DRIVER_MDNS"],
                      ["PLATFORM_TXW81X"], ["PLATFORM_RTL8196C"]):
            with self.subTest(flags=flags):
                cmd = [os.environ.get("CC", "gcc"), "-x", "c", "-w", *["-D" + f for f in flags]]

                def compile_c(code, *options):
                    return subprocess.run([*cmd, *options, "-"], input=prefix + code,
                                          capture_output=True, check=True, text=True)

                original = compile_c(table, "-E", "-P").stdout
                expected = re.findall(r'\{\s*"(\w+)"', original)
                log = compile_c(instrument(table), "-fsyntax-only").stderr
                self.assertCountEqual(parse_log(log)["drivers"], expected)

    def test_reject_incomplete_or_ambiguous_records(self):
        good = record()
        self.assertEqual(parse_log(good + "\n" + good)["drivers"], ["Example"])
        for bad in ("", good[:-2], record(bits="0"), record("A,a"), good + "\n" + record("Other")):
            with self.assertRaises(ValueError):
                parse_log(bad)

    def test_mt7687_redirected_diagnostics(self):
        with tempfile.TemporaryDirectory() as temp:
            log = Path(temp) / "build.log"
            log.write_text("TOTAL BUILD: PASS")
            sdk = log.parent / "sdk/OpenMT7687/out/mt7687_hdk/openbeken/log/err.log"
            sdk.parent.mkdir(parents=True)
            sdk.write_text(record("NTP,I2C"))
            self.assertEqual(parse_log(read_build_log("OpenMT7687", log))["drivers"], ["I2C", "NTP"])
            with self.assertRaises(ValueError):
                parse_log(read_build_log("OpenBK7231N", log))
            log.write_text(record("Other"))
            with self.assertRaisesRegex(ValueError, "conflicting"):
                parse_log(read_build_log("OpenMT7687", log))

    def test_nested_artifacts_match_only_sibling_files(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            nested = root / "version_battery"
            nested.mkdir()
            keys = [("OpenBK7231N", "default"), ("OpenBK7231N", "battery")]
            for folder, key in zip((root, nested), keys):
                (folder / "image.bin").touch()
                collect(folder, *key, record())
            rows = load(root, keys)
            self.assertEqual(rows[0]["files"], ["image.bin"])
            self.assertEqual(rows[1]["files"], ["version_battery/image.bin"])
            (nested / "image.bin").unlink()
            with self.assertRaisesRegex(ValueError, "packaged"):
                load(root, keys)

    def test_compact_catalogue_preserves_feature_differences(self):
        rows = [dict(platform=name, variant="default", drivers=["NTP"], files=[name + ".bin"],
                     features=["MQTT", "NTP"] + extra)
                for name, extra in (("A", []), ("B", []), ("C", ["Berry"]))]
        doc = render(rows, "1.2.3", "abcdef")
        self.assertEqual(doc.count("MQTT"), 1)
        self.assertIn("A (default)<br>B (default)", doc)
        self.assertIn("| C (default) | Berry | [NTP] |", doc)
        self.assertEqual(doc.count("[NTP]:"), 1)

    def test_driver_links_preserve_unknown_drivers_and_snapshot_comparison(self):
        rows = [dict(platform="A", variant="default", drivers=["IR_Proxy", "Example"], features=[])]
        matrix = render_matrix(rows)
        self.assertIn("| A (default) | – | [IR_Proxy], Example |", matrix)
        self.assertIn("[IR_Proxy]: https://github.com/openshwprojects/OpenBK7231T_App/"
                      "blob/main/docs/drivers.md#driver-ir_proxy", matrix)
        guide = "<!-- driver-matrix -->\n" + matrix + "\n<!-- /driver-matrix -->"
        self.assertTrue(snapshot_matches(rows, guide))
        self.assertFalse(snapshot_matches(rows, guide.replace("[IR_Proxy]", "[IR]")))

    def test_snapshot_compares_only_the_matrix(self):
        rows = [dict(platform="A", variant="default", drivers=["NTP"], features=["MQTT"], files=["a.bin"])]
        guide = "old version\n<!-- driver-matrix -->\n" + render_matrix(rows) + "\n<!-- /driver-matrix -->"
        rows[0]["files"] = ["b.bin"]
        self.assertTrue(snapshot_matches(rows, guide))
        self.assertFalse(snapshot_matches(rows, ""))
        self.assertFalse(snapshot_matches(rows, guide.replace("<!-- /driver-matrix -->", "")))
        self.assertFalse(snapshot_matches(rows, guide.replace("MQTT", "Berry")))
        rows[0]["drivers"].append("Test")
        self.assertFalse(snapshot_matches(rows, guide))

    def test_snapshot_ignores_formatting_order_and_grouping(self):
        rows = [dict(platform=p, variant="default", drivers=["NTP", "Wemo"],
                     features=["MQTT", "HA", "NTP"] + extra)
                for p, extra in (("A", []), ("B", []), ("C", ["Berry", "Tasmota JSON"]))]
        guide = """<!-- driver-matrix -->
**Included in every build** — MQTT, HA

Reworded legend.

Build (variant) | Additional features | Drivers
:----- | :---: | ---:
C (default) | Tasmota JSON,  Berry | Wemo, NTP
B (default) <br /> A (default) | - | NTP, Wemo
<!-- /driver-matrix -->"""
        self.assertTrue(snapshot_matches(rows, guide.replace("\n", "  \r\n")))
        self.assertTrue(snapshot_matches(rows, guide.replace("NTP", "`NTP`").replace("Berry", "**Berry**")))
        self.assertTrue(snapshot_matches(rows[::-1], guide.replace(" <br /> ", " | – | Wemo, NTP\n")))
        for bad in (guide.replace("B (default)", "A (default)"),
                    guide.replace("C (default)", "C (berry)"),
                    guide.replace("Tasmota JSON,  Berry", "Berry"),
                    guide.replace("Wemo, NTP", "NTP"),
                    guide.replace(":-----", "broken"),
                    guide.replace(" | - |", " | - | extra |"),
                    guide.replace(" | - |", "\n\n | - |")):
            with self.subTest(bad=bad):
                self.assertFalse(snapshot_matches(rows, bad))

    def test_full_matrix_and_missing_inputs(self):
        expected = builds()
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for i, (platform, variant) in enumerate(expected):
                folder = root / str(i)
                folder.mkdir()
                firmware = folder / f"image-{i}.bin"
                firmware.touch()
                collect(folder, platform, variant, record("Another,Example"))
                for file in folder.iterdir():
                    file.rename(root / file.name)
            rows = load(root, expected)
            self.assertEqual(len(rows), len(expected))
            doc = render(rows, "1.2.3", "abcdef")
            self.assertEqual(doc.count("Another, Example"), 1)
            self.assertIn("image-0.bin", doc)
            extra = root / "unclaimed.img"
            extra.touch()
            with self.assertRaisesRegex(ValueError, "without a compiler manifest"):
                load(root, expected)
            extra.unlink()
            manifest = next(root.glob("*.json"))
            duplicate = root / "catalogue-duplicate.json"
            shutil.copyfile(manifest, duplicate)
            with self.assertRaisesRegex(ValueError, "duplicate"):
                load(root, expected)
            duplicate.unlink()
            (root / "image-0.bin").unlink()
            with self.assertRaisesRegex(ValueError, "packaged"):
                load(root, expected)
            (root / "image-0.bin").touch()
            manifest.unlink()
            with self.assertRaisesRegex(ValueError, "Missing"):
                load(root, expected)

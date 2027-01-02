"""Offline regression tests for the BK7236 release packer."""

import contextlib
import io
import lzma
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch
import zlib

import package


SDK_PARTITIONS = """Name,Offset,Size,Execute,Read,Write
primary_bootloader,0x00000000,68K,True,True,False
primary_cpu0_app,0x00011000,2244K,True,True,False
obk_lfs,0x00275000,64K,False,True,True
ota,0x00285000,1288K,False,True,True
ota_manager,0x003c7000,8K,False,True,True
usr_config,0x003c9000,188K,False,True,False
obk_config,0x003f8000,8K,False,True,True
easyflash,0x003fa000,8K,False,True,True
sys_rf,0x003fe000,4K,False,True,True
sys_net,0x003ff000,4K,False,True,True
"""


class PackageTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.build = Path(temporary.name)
        self.output = self.build / "output"
        for folder in ("partitions", "bk7236", "package"):
            (self.build / folder).mkdir()
        self.partitions = self.build / "partitions" / "partitions.csv"
        self.partitions.write_text(SDK_PARTITIONS, encoding="ascii")
        app = bytes(range(47))
        (self.build / "bk7236" / "app.bin").write_bytes(app)
        self.padded_app = app + b"\xff" * 17
        self.framed_app = b"".join(
            package.flash_frame(self.padded_app[i:i + 32]) for i in (0, 32)
        )
        self.loader = b"\xff" * 0x11000
        self.sdk_image = self.build / "package" / "all-app.bin"
        self.sdk_image.write_bytes(self.loader + self.framed_app)

    def test_uart_and_ota_share_application(self):
        with patch.object(package, "make_loader", return_value=self.loader), contextlib.redirect_stdout(io.StringIO()):
            package.package(self.build, self.output, "test", b"")

        qio = (self.output / "OpenBK7236_QIO_test.bin").read_bytes()
        ota = (self.output / "OpenBK7236_test_PCZL.bin").read_bytes()
        self.assertEqual(qio, self.loader + package.pad(self.framed_app, 4096))
        self.assertEqual({p.name for p in self.output.iterdir()}, {
            "OpenBK7236_QIO_test.bin", "OpenBK7236_test_PCZL.bin",
        })
        self.assertEqual(ota[:8], b"MMM\x00PCZL")
        self.assertEqual(struct.unpack_from("<I", ota, 16)[0], len(self.padded_app))
        self.assertEqual(struct.unpack_from("<I", ota, 32)[0], len(ota) - 64)
        self.assertEqual(struct.unpack_from("<I", ota, 36)[0], zlib.crc32(ota[64:]))
        self.assertEqual(lzma.decompress(ota[64:]), self.padded_app)

    def test_rejects_partition_drift_before_writing_artifacts(self):
        for old, new in (
            ("obk_lfs,0x00275000,64K", "obk_lfs,0x00275000,32K"),
            ("obk_config,0x003f8000", "obk_config,0x003f7000"),
            ("easyflash,0x003fa000", "easyflash,0x003fc000"),
            ("sys_rf,0x003fe000", "sys_rf,0x003fd000"),
            ("usr_config,0x003c9000,188K,False,True,False", "usr_config,0x003c9000,188K,False,True,True"),
        ):
            with self.subTest(partition=old):
                self.partitions.write_text(SDK_PARTITIONS.replace(old, new), encoding="ascii")
                with self.assertRaisesRegex(ValueError, "incompatible with the supported Tuya layout"):
                    package.package(self.build, self.output, "test", b"")
                self.assertFalse(self.output.exists())

    def test_rejects_mismatched_sdk_app(self):
        image = bytearray(self.sdk_image.read_bytes())
        image[0x11000] ^= 1
        self.sdk_image.write_bytes(image)
        with self.assertRaisesRegex(ValueError, "does not match the raw app"):
            package.package(self.build, self.output, "test", b"")
        self.assertFalse(self.output.exists())

    def test_rejects_unpinned_loader(self):
        with self.assertRaisesRegex(ValueError, "does not match the pinned source"):
            package.package(self.build, self.output, "test", b"other loader")
        self.assertFalse(self.output.exists())


if __name__ == "__main__":
    unittest.main()

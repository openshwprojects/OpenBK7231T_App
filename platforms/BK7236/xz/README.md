# XZ Embedded

Source is [XZ Embedded v2024-12-30](https://github.com/tukaani-project/xz-embedded/tree/ae63ae3a36ed01724674e8f3d750dc47bf125410), under the 0BSD license in COPYING. Only the streaming LZMA2 decoder and CRC32 are included. The BK7236 build uses the SDK allocator and a fixed 4 KiB dictionary to validate the full stream before asking the bootloader to install it.

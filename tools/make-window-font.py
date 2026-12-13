#!/usr/bin/env python3
"""Generate the Ran window add-on's 6x8 ASCII and Russian sprite atlas with Python stdlib."""
from pathlib import Path
from struct import pack
import sys
from zlib import compress, crc32

# Original small block-letter glyphs: seven rows, five bits per row.
# Lowercase deliberately uses small-console-style capitals.
GLYPHS = {
    "!": "04 04 04 04 04 00 04", '"': "0a 0a 0a 00 00 00 00", "#": "0a 0a 1f 0a 1f 0a 0a",
    "$": "04 0f 14 0e 05 1e 04", "%": "19 1a 02 04 08 0b 13", "&": "0c 12 14 08 15 12 0d",
    "'": "04 04 08 00 00 00 00", "(": "02 04 08 08 08 04 02", ")": "08 04 02 02 02 04 08",
    "*": "00 15 0e 1f 0e 15 00", "+": "00 04 04 1f 04 04 00", ",": "00 00 00 00 04 04 08",
    "-": "00 00 00 1f 00 00 00", ".": "00 00 00 00 00 00 04", "/": "01 01 02 04 08 10 10",
    "0": "0e 11 13 15 19 11 0e", "1": "04 0c 04 04 04 04 0e", "2": "0e 11 01 02 04 08 1f",
    "3": "1e 01 01 0e 01 01 1e", "4": "02 06 0a 12 1f 02 02", "5": "1f 10 10 1e 01 01 1e",
    "6": "06 08 10 1e 11 11 0e", "7": "1f 01 02 04 08 08 08", "8": "0e 11 11 0e 11 11 0e",
    "9": "0e 11 11 0f 01 02 0c", ":": "00 00 04 00 04 00 00", ";": "00 00 04 00 04 04 08",
    "<": "01 02 04 08 04 02 01", "=": "00 00 1f 00 1f 00 00", ">": "10 08 04 02 04 08 10",
    "?": "0e 11 01 02 04 00 04", "@": "0e 11 17 15 17 10 0f", "A": "0e 11 11 1f 11 11 11",
    "B": "1e 11 11 1e 11 11 1e", "C": "0f 10 10 10 10 10 0f", "D": "1e 11 11 11 11 11 1e",
    "E": "1f 10 10 1e 10 10 1f", "F": "1f 10 10 1e 10 10 10", "G": "0f 10 10 13 11 11 0f",
    "H": "11 11 11 1f 11 11 11", "I": "0e 04 04 04 04 04 0e", "J": "07 02 02 02 02 12 0c",
    "K": "11 12 14 18 14 12 11", "L": "10 10 10 10 10 10 1f", "M": "11 1b 15 15 11 11 11",
    "N": "11 19 15 13 11 11 11", "O": "0e 11 11 11 11 11 0e", "P": "1e 11 11 1e 10 10 10",
    "Q": "0e 11 11 11 15 12 0d", "R": "1e 11 11 1e 14 12 11", "S": "0f 10 10 0e 01 01 1e",
    "T": "1f 04 04 04 04 04 04", "U": "11 11 11 11 11 11 0e", "V": "11 11 11 11 11 0a 04",
    "W": "11 11 11 15 15 1b 11", "X": "11 11 0a 04 0a 11 11", "Y": "11 11 0a 04 04 04 04",
    "Z": "1f 01 02 04 08 10 1f", "[": "0e 08 08 08 08 08 0e", "\\": "10 10 08 04 02 01 01",
    "]": "0e 02 02 02 02 02 0e", "^": "04 0a 11 00 00 00 00", "_": "00 00 00 00 00 00 1f",
    "`": "08 04 02 00 00 00 00", "{": "03 04 04 08 04 04 03", "|": "04 04 04 04 04 04 04",
    "}": "18 04 04 02 04 04 18", "~": "00 00 00 09 16 00 00",
    "Б": "1f 10 10 1e 11 11 1e", "Г": "1f 10 10 10 10 10 10", "Д": "06 0a 0a 0a 0a 1f 11",
    "Ё": "0a 00 1f 10 1e 10 1f", "Ж": "15 15 0e 04 0e 15 15", "З": "1e 01 01 0e 01 01 1e",
    "И": "11 11 13 15 19 11 11", "Й": "0a 04 11 13 15 19 11", "Л": "07 09 09 09 09 09 11",
    "П": "1f 11 11 11 11 11 11", "У": "11 11 0a 04 04 08 10", "Ф": "04 0e 15 15 15 0e 04",
    "Ц": "12 12 12 12 12 1f 01", "Ч": "11 11 11 0f 01 01 01", "Ш": "15 15 15 15 15 15 1f",
    "Щ": "15 15 15 15 15 1f 01", "Ъ": "18 08 08 0e 09 09 0e", "Ы": "11 11 11 1d 15 15 1d",
    "Ь": "10 10 10 1e 11 11 1e", "Э": "0e 11 01 07 01 11 0e", "Ю": "12 15 15 1d 15 15 12",
    "Я": "0f 11 11 0f 05 09 11",
}


def chunk(tag, data):
    return pack("!I", len(data)) + tag + data + pack("!I", crc32(tag + data))


def atlas():
    alphabet = "".join(map(chr, range(32, 127))) + "".join(map(chr, range(0x410, 0x450))) + "Ёё"
    lookalikes = dict(zip("АВЕКМНОРСТХ", "ABEKMHOPCTX", strict=True))
    width, height = 16 * 6, ((len(alphabet) + 15) // 16) * 8
    pixels = bytearray(width * height * 4)
    for index, char in enumerate(alphabet):
        if char == " ":
            continue
        top, left = (index // 16) * 8, (index % 16) * 6
        upper = char.upper()
        rows = bytes.fromhex(GLYPHS[lookalikes.get(upper, upper)])
        assert len(rows) == 7 and all(bits < 32 for bits in rows)
        for row, bits in enumerate(rows):
            for col in range(5):
                if bits & (16 >> col):
                    p = ((top + row) * width + left + col) * 4
                    pixels[p:p + 4] = b"\xff\xff\xff\xff"
    rows = b"".join(b"\0" + pixels[i:i + width * 4] for i in range(0, len(pixels), width * 4))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", pack("!IIBBBBB", width, height, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", compress(rows, 9)) + chunk(b"IEND", b""))


if __name__ == "__main__":
    default = Path(__file__).resolve().parents[1] / "addons/vulkan_window/ui-font.png"
    (Path(sys.argv[1]) if len(sys.argv) > 1 else default).write_bytes(atlas())

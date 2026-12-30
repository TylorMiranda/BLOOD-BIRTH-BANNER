#!/usr/bin/env python3
"""Writes the two small Flash files the menu starts from. Everything else is drawn by the plugin.

The text templates use the game's own font name, so any font or UI mod applies.
bloodbirthbanner_art.swf also imports the button icons in skyui/buttonart.swf, which UI mods
replace. The plugin uses it only when that file is installed.
"""
import struct, sys


def bits(values):
    s = "".join(format(v & ((1 << n) - 1), f"0{n}b") for v, n in values)
    s += "0" * (-len(s) % 8)
    return bytes(int(s[i:i + 8], 2) for i in range(0, len(s), 8))


def rect(w, h):
    w, h = w * 20, h * 20
    n = max(w, h).bit_length() + 1
    return bits([(n, 5), (0, n), (w, n), (0, n), (h, n)])


def tag(code, data=b""):
    if len(data) < 63:
        return struct.pack("<H", code << 6 | len(data)) + data
    return struct.pack("<HI", code << 6 | 63, len(data)) + data


def imports(url, char, name):
    return tag(71, url.encode() + b"\0\x01\x00" + struct.pack("<HH", 1, char) + name.encode() + b"\0")


def text(char, wrap):
    # HasText=0 WordWrap Multiline Password ReadOnly HasTextColor HasMaxLength HasFont
    first = (0x60 if wrap else 0) | 0x08 | 0x04 | 0x01
    # HasFontClass AutoSize HasLayout NoSelect Border WasStatic HTML UseOutlines
    second = 0x20 | 0x10 | 0x01
    body = struct.pack("<H", char) + rect(400, 28) + bytes([first, second])
    body += struct.pack("<HH", 1, 20 * 20) + b"\xff\xff\xff\xff"
    body += struct.pack("<BHHHh", 0, 0, 0, 0, 40) + b"\0"
    return tag(37, body)


def sprite(char, child):
    place = tag(26, bytes([0x26]) + struct.pack("<HH", 1, child) + b"\0" + b"t\0")
    return tag(39, struct.pack("<HH", char, 1) + place + tag(1) + tag(0))


def export(char, name):
    return tag(56, struct.pack("<HH", 1, char) + name.encode() + b"\0")


def build(icons):
    body = tag(69, struct.pack("<I", 0)) + tag(9, b"\0\0\0")
    body += imports("gfxfontlib.swf", 1, "$EverywhereMediumFont")
    if icons:
        body += imports("skyui/buttonart.swf", 9, "ButtonArt") + export(9, "BBBButton")
    body += text(2, False) + sprite(3, 2) + export(3, "BBBLine")
    body += text(4, True) + sprite(5, 4) + export(5, "BBBText")
    body += tag(1) + tag(0)
    head = rect(1280, 720) + struct.pack("<HH", 30 << 8, 1)
    size = 8 + len(head) + len(body)
    return b"FWS\x0a" + struct.pack("<I", size) + head + body


out = sys.argv[1] if len(sys.argv) > 1 else "data/Interface"
open(f"{out}/bloodbirthbanner.swf", "wb").write(build(False))
open(f"{out}/bloodbirthbanner_art.swf", "wb").write(build(True))

# SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
"""Validate the public subset of version 3 editor files before invoking Pingus."""

import base64
import hashlib
import json
import re
import zlib
from dataclasses import dataclass
from pathlib import Path

from PIL import Image, ImageDraw

MAX_RAW = 512 * 1024
MAX_COMPRESSED = 64 * 1024
MAX_OBJECTS = 2048
ASSETS = "pingus-0.8"
ACTIONS = "basher blocker boarder bomber bridger climber digger floater jumper miner slider superman".split()
OBJECTS = {
    "groundpiece": "type surface",
    "liquid": "surface speed repeat",
    "snow-generator": "intensity",
    "hotspot": "surface speed parallax",
    "solidcolor-background": "colori",
    "surface-background": "surface colori stretch-x stretch-y keep-aspect scroll-x scroll-y para-x para-y",
    "entrance": "owner-id direction release-rate",
    "exit": "surface owner-id",
    "prefab": "name overrides",
    "spike": "", "smasher": "", "laser_exit": "", "hammer": "", "fake_exit": "", "guillotine": "",
}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def pack(raw):
    require(len(raw) <= MAX_RAW, "Level too large")
    compressed = zlib.compress(raw, 9)
    require(len(compressed) <= MAX_COMPRESSED, "Compressed level too large")
    return base64.b64encode(compressed).decode("ascii")


def unpack(payload):
    require(len(payload) <= 4 * ((MAX_COMPRESSED + 2) // 3), "Encoded level too large")
    compressed = base64.b64decode(payload, validate=True)
    require(len(compressed) <= MAX_COMPRESSED, "Compressed level too large")
    stream = zlib.decompressobj()
    try:
        raw = stream.decompress(compressed, MAX_RAW + 1)
    except zlib.error as exc:
        raise ValueError("Invalid compression") from exc
    require(len(raw) <= MAX_RAW and stream.eof and not stream.unused_data, "Invalid level size or stream")
    return raw


# Only the editor's simple lists, strings, decimal numbers and booleans.
# Bound nesting before building the tree. Reject dotted lists, extensions,
# duplicate fields and trailing expressions instead of guessing semantics.
TOKEN = re.compile(r'''((?:[ \t\r\n]+|;[^\n]*))|([()])|("(?:[^"\\\x00-\x1f]|\\["\\nt])*")|([^\s();"\\]+)''')


def parse(text):
    stack = [[]]
    offset = 0
    count = 0
    while offset < len(text):
        match = TOKEN.match(text, offset)
        require(match, "Invalid level token")
        offset = match.end()
        skip, bracket, quoted, atom = match.groups()
        if skip:
            continue
        count += 1
        require(count <= 100000 and len(stack) <= 12, "Excessive nesting or token count")
        if bracket == "(":
            stack.append([])
        elif bracket == ")":
            require(len(stack) > 1 and stack[-1], "Unbalanced or empty list")
            node = stack.pop()
            require(type(node[0]) is str and re.fullmatch("[a-z][a-z0-9_-]*", node[0]), "Invalid field")
            stack[-1].append(node)
        elif not stack[-1]:
            require(atom and len(atom) <= 64, "Expected field name")
            stack[-1].append(atom)
        elif quoted:
            value = json.loads(quoted)
            require(len(value) <= 4096, "String too long")
            stack[-1].append(value)
        elif atom in ("#t", "#f"):
            stack[-1].append(atom == "#t")
        else:
            require(re.fullmatch(r"-?[0-9]{1,8}(?:\.[0-9]{1,12})?", atom), "Invalid number")
            stack[-1].append(float(atom) if "." in atom else int(atom))
    require(len(stack) == 1 and len(stack[0]) == 1 and isinstance(stack[0][0], list), "Expected one level")
    return stack[0][0]


def fields(nodes, allowed):
    result = {}
    for node in nodes:
        require(type(node) is list and node[0] in allowed and node[0] not in result, "Invalid or duplicate field")
        result[node[0]] = node[1:]
    return result


def scalar(mapping, name, kind=str):
    values = mapping.get(name, [])
    require(len(values) == 1 and type(values[0]) is kind, f"Invalid {name}")
    return values[0]


def integer(mapping, name, low, high):
    value = scalar(mapping, name, int)
    require(low <= value <= high, f"Out of range {name}")
    return value


def resource(root, name, suffixes):
    require(re.fullmatch(r"[a-zA-Z0-9_-][a-zA-Z0-9_.-]*(?:/[a-zA-Z0-9_-][a-zA-Z0-9_.-]*)*", name)
            and len(name) <= 192, "Unsafe resource path")
    for suffix in suffixes:
        path = root / (name + suffix)
        if path.is_file() and path.resolve().is_relative_to(root.resolve()):
            return path
    raise ValueError(f"Missing bundled resource {name}")


def entrance(props):
    if "owner-id" in props:
        integer(props, "owner-id", 0, 0)
    if "release-rate" in props:
        integer(props, "release-rate", 1, 10000)
    if "direction" in props:
        require(scalar(props, "direction") in ("left", "right", "misc"), "Invalid direction")


@dataclass
class Level:
    raw: bytes
    title: str
    author: str
    license: str
    size: tuple
    pieces: list

    @property
    def checksum(self):
        return hashlib.sha256(self.raw).hexdigest()

    def thumbnail(self, output):
        # A local terrain overview. Never fetch images from event tags.
        ratio = min(320 / self.size[0], 200 / self.size[1])
        canvas = Image.new("RGB", tuple(round(n * ratio) for n in self.size), "#203149")
        draw = ImageDraw.Draw(canvas)
        for kind, x, y, image, modifier in self.pieces:
            left, top = round(x * ratio), round(y * ratio)
            if kind == "groundpiece":
                with Image.open(image) as source:
                    tile = source.convert("RGBA")
                if modifier.endswith("FLIP"):
                    tile = tile.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
                angle = int(modifier.removesuffix("FLIP")[3:])
                tile = tile.rotate(-angle, expand=True)
                tile = tile.resize(tuple(max(1, round(n * ratio)) for n in tile.size))
                canvas.paste(tile, (left, top), tile)
            else:
                color = "#62ed9c" if kind == "exit" else "#ffd354"
                draw.ellipse((left-3, top-3, left+3, top+3), fill=color)
        canvas.save(output, "PNG")


def validate(raw: bytes, data: Path):
    require(0 < len(raw) <= MAX_RAW and b"\0" not in raw, "Invalid level file")
    root = parse(raw.decode("utf-8"))
    require(root[0] == "pingus-level", "Expected a Pingus level")
    level = fields(root[1:], {"version", "head", "objects"})
    integer(level, "version", 3, 3)
    head = fields(level.get("head", []), {
        "license", "levelname", "author", "description", "music", "levelsize",
        "actions", "number-of-pingus", "number-to-save", "time"})
    title = scalar(head, "levelname")
    require(title.strip() and len(title) <= 120 and title.isprintable(), "Invalid level title")
    license_name = scalar(head, "license")
    require(license_name in ("GPLv3+", "GPL-3.0-or-later", "CC0-1.0", "CC-BY-SA-4.0"), "Unsupported license")
    scalar(head, "description")
    author = scalar(head, "author")
    require(len(author) <= 200 and author.isprintable(), "Invalid author")
    music = scalar(head, "music")
    if music not in ("", "none"):
        resource(data / "music", music, [""])
    size = head.get("levelsize", [])
    require(len(size) == 2 and all(type(n) is int and 256 <= n <= 8192 for n in size)
            and size[0] * size[1] <= 8388608, "Invalid level dimensions")
    total = integer(head, "number-of-pingus", 1, 256)
    integer(head, "number-to-save", 1, total)
    integer(head, "time", -1, 180000)
    require("actions" in head, "Missing actions")
    actions = fields(head["actions"], ACTIONS)
    for name in actions:
        integer(actions, name, 0, 10000)

    objects = level.get("objects", [])
    require(1 <= len(objects) <= MAX_OBJECTS, "Invalid object count")
    pieces = []
    counts = {"exit": 0, "entrance": 0}
    pixels = repeats = snowfall = 0
    for obj in objects:
        require(type(obj) is list and obj[0] in OBJECTS, "Unsupported object")
        kind = obj[0]
        props = fields(obj[1:], ["position"] + OBJECTS[kind].split())
        pos = props.get("position", [])
        require(len(pos) == 3 and all(type(n) in (int, float) and abs(n) <= 16384 for n in pos),
                "Invalid object position")
        image, modifier = None, "ROT0"
        if "surface" in OBJECTS[kind].split():
            surface = fields(props.get("surface", []), {"image", "modifier"})
            name = scalar(surface, "image")
            require(name.split("/")[0] in {"groundpieces", "entrances", "exits", "textures", "hotspots", "liquids"},
                    "Unsupported image category")
            if kind == "liquid":
                require(name.startswith("liquids/"), "Invalid liquid")
                repeats += integer(props, "repeat", 1, 256)
                require(repeats <= 512, "Excessive liquid repetition")
            image = resource(data / "images", name, [".png", ".jpg"])
            with Image.open(image) as source:
                pixels += source.width * source.height
            require(pixels <= 32 * 1024 * 1024, "Too much image data")
            modifier = scalar(surface, "modifier")
            require(re.fullmatch(r"ROT(?:0|90|180|270)(?:FLIP)?", modifier), "Invalid modifier")
        if kind == "groundpiece":
            require(scalar(props, "type") in ("ground", "solid", "transparent", "water", "lava", "bridge", "remove"),
                    "Invalid ground type")
        if kind == "snow-generator":
            values = props.get("intensity", [1])
            require(len(values) == 1 and type(values[0]) in (int, float)
                    and 0 <= values[0] <= 4, "Invalid snow intensity")
            snowfall += values[0]
            require(snowfall <= 4, "Too much snow")
        if kind == "prefab":
            name = scalar(props, "name")
            require(name.startswith("prefabs/entrances/"), "Only bundled entrances can be expanded")
            resource(data, name, [".prefab"])
            entrance(fields(props.get("overrides", []), {"direction", "owner-id", "release-rate"}))
            kind = "entrance"
        elif kind in counts:
            entrance(props)
        if kind in counts:
            counts[kind] += 1
            require(counts[kind] <= 16 and 0 <= pos[0] < size[0] and 0 <= pos[1] < size[1],
                    "Invalid entrance or exit")
        if kind in ("groundpiece", "exit", "entrance"):
            pieces.append((kind, pos[0], pos[1], image, modifier))
        if "colori" in props:
            color = props["colori"]
            require(len(color) == 4 and all(type(n) is int and 0 <= n <= 255 for n in color), "Invalid color")
        for key in ("stretch-x", "stretch-y", "keep-aspect"):
            if key in props:
                scalar(props, key, bool)
        if "speed" in props:
            integer(props, "speed", -1000, 1000)
        for key in ("scroll-x", "scroll-y", "para-x", "para-y", "parallax"):
            if key in props:
                require(len(props[key]) == 1 and type(props[key][0]) in (float, int)
                        and abs(props[key][0]) <= 100, "Invalid background motion")
    require(all(counts.values()), "Missing entrance or exit")
    return Level(raw, title, author, license_name, tuple(size), pieces)

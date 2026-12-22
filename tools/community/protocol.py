# SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
"""NIP-01 events and the Pingus group message format."""

import hashlib
import json
import re
import tempfile
import time
from pathlib import Path

from coincurve import PublicKeyXOnly

from level import ASSETS, pack, require, unpack, validate

HEX = re.compile("[0-9a-f]{64}")
DIFFICULTIES = ("easy", "medium", "hard", "expert")
FORMAT = "pingus-level-v1"


def encode(value):
    return json.dumps(value, ensure_ascii=False, separators=(",", ":"), allow_nan=False)


def decode(message):
    def unique(items):
        result = dict(items)
        require(len(result) == len(items), "Duplicate JSON field")
        return result

    try:
        return json.loads(message, object_pairs_hook=unique)
    except RecursionError as exc:
        raise ValueError("JSON too deeply nested") from exc


def atomic(path, content):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as out:
        temporary = Path(out.name)
        try:
            out.write(content)
            out.close()
            temporary.replace(path)
        finally:
            temporary.unlink(missing_ok=True)


def bounded(path, limit):
    with path.open("rb") as stream:
        raw = stream.read(limit + 1)
    require(len(raw) <= limit, "File too large")
    return raw


def digest(event):
    fields = [event[key] for key in ("pubkey", "created_at", "kind", "tags", "content")]
    return hashlib.sha256(encode([0, *fields]).encode()).digest()


def sign(key, kind, tags, content=""):
    event = dict(pubkey=key.public_key_xonly.format().hex(), created_at=int(time.time()),
                 kind=kind, tags=tags, content=content)
    identifier = digest(event)
    return dict(event, id=identifier.hex(), sig=key.sign_schnorr(identifier).hex())


def verified(event):
    if not isinstance(event, dict):
        return False
    try:
        if not (HEX.fullmatch(event["pubkey"]) and HEX.fullmatch(event["id"])
                and re.fullmatch("[0-9a-f]{128}", event["sig"])
                and type(event["kind"]) is int and 0 <= event["kind"] <= 65535
                and type(event["created_at"]) is int and 0 <= event["created_at"] <= time.time() + 600
                and isinstance(event["content"], str) and isinstance(event["tags"], list)
                and len(event["tags"]) <= 4096
                and all(isinstance(t, list) and t and all(isinstance(s, str) for s in t)
                        for t in event["tags"])):
            return False
        identifier = digest(event)
        return (event["id"] == identifier.hex()
                and PublicKeyXOnly(bytes.fromhex(event["pubkey"])).verify(bytes.fromhex(event["sig"]), identifier))
    except (KeyError, ValueError, TypeError):
        return False


def tags(event, key):
    return [t[1:] for t in event["tags"] if t[0] == key]


def one(event, key):
    values = tags(event, key)
    require(len(values) == 1 and len(values[0]) == 1, f"Expected one {key} value")
    return values[0][0]


def check_group(event, relay_key, group):
    require(verified(event) and event["kind"] == 39000 and event["pubkey"] == relay_key
            and one(event, "d") == group, "Unverified group metadata")
    require(not tags(event, "private"), "Only public groups are supported")
    kinds = tags(event, "supported_kinds")
    require(not kinds or (len(kinds) == 1 and "9" in kinds[0]), "Group does not accept kind 9")


def make_level(key, group, level, difficulty, labels, prior, timeline):
    require(difficulty in DIFFICULTIES, "Invalid difficulty")
    require(len(labels) <= 8 and all(re.fullmatch("[a-z0-9-]{1,32}", label) for label in labels),
            "Use up to eight lowercase tags")
    author = key.public_key_xonly.format().hex()
    previous = []
    for event in timeline[:50]:
        if event["pubkey"] != author and event["id"][:8] not in previous:
            previous.append(event["id"][:8])
            if len(previous) == 3:
                break
    fields = [["h", group], ["t", FORMAT], ["title", level.title], ["license", level.license],
              ["difficulty", difficulty], ["x", level.checksum], ["assets", ASSETS],
              ["pingus", "1", "zlib+base64", pack(level.raw)]]
    fields.extend(["t", label] for label in labels if label != FORMAT)
    if previous:
        fields.append(["previous", *previous])
    if prior:
        require(HEX.fullmatch(prior), "Invalid previous revision ID")
        fields.append(["revision", prior])
    return sign(key, 9, fields, f"Pingus level: {level.title} ({difficulty})")


def read_level(event, group, data):
    require(verified(event) and event["kind"] == 9 and one(event, "h") == group
            and [FORMAT] in tags(event, "t"), "Unverified level or wrong group")
    require(one(event, "assets") == ASSETS and one(event, "difficulty") in DIFFICULTIES,
            "Unsupported assets or difficulty")
    if tags(event, "revision"):
        require(HEX.fullmatch(one(event, "revision")), "Invalid previous revision")
    payload = tags(event, "pingus")
    require(len(payload) == 1 and len(payload[0]) == 3 and payload[0][:2] == ["1", "zlib+base64"],
            "Unsupported Pingus payload")
    level = validate(unpack(payload[0][2]), data)
    require(one(event, "x") == level.checksum and one(event, "title") == level.title
            and one(event, "license") == level.license, "Level metadata mismatch")
    return level

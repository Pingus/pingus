# SPDX-FileCopyrightText: 2026 Ingo Ruhnke
# SPDX-License-Identifier: GPL-3.0-or-later
"""Signing identities kept in the user's profile, and their NIP-19 form."""

import re
from pathlib import Path

from coincurve import PrivateKey

from level import require
from protocol import HEX, atomic, bounded, decode, encode

CHARSET = "qpzry9x8gf2tvdw0s3jn54khce6mua7l"
NAME = re.compile(r"\w(?:[\w .-]{0,30}[\w.-])?")


def polymod(values):
    check = 1
    for value in values:
        top = check >> 25
        check = (check & 0x1ffffff) << 5 ^ value
        for i, generator in enumerate((0x3b6a57b2, 0x26508e6d, 0x1ea119fa, 0x3d4233dd, 0x2a1462b3)):
            if top >> i & 1:
                check ^= generator
    return check


def expand(prefix):
    return [ord(c) >> 5 for c in prefix] + [0] + [ord(c) & 31 for c in prefix]


def regroup(values, source, target, pad):
    bits = accumulator = 0
    result = []
    for value in values:
        accumulator = accumulator << source | value
        bits += source
        while bits >= target:
            bits -= target
            result.append(accumulator >> bits & (1 << target) - 1)
        accumulator &= (1 << bits) - 1
    if pad:
        if bits:
            result.append(accumulator << target - bits)
    else:
        require(bits < source and accumulator == 0, "Invalid key padding")
    return result


def bech32(prefix, raw):
    data = regroup(raw, 8, 5, True)
    check = polymod(expand(prefix) + data + [0] * 6) ^ 1
    data += [check >> 5 * (5 - i) & 31 for i in range(6)]
    return prefix + "1" + "".join(CHARSET[value] for value in data)


def parse_secret(text):
    """Accept a NIP-19 nsec or 64 hex digits. Never echo the input in errors."""
    text = text.strip()
    if HEX.fullmatch(text):
        raw = bytes.fromhex(text)
    else:
        if text == text.upper():
            text = text.lower()
        require(re.fullmatch(f"nsec1[{CHARSET}]{{58}}", text), "The clipboard does not hold an nsec1 secret key")
        data = [CHARSET.index(c) for c in text[5:]]
        require(polymod(expand("nsec") + data) == 1, "Mistyped secret key")
        raw = bytes(regroup(data[:-6], 5, 8, False))
    try:
        return PrivateKey(raw)
    except ValueError:
        raise ValueError("Invalid secret key") from None


def public(key):
    return key.public_key_xonly.format().hex()


def npub(identifier):
    return bech32("npub", bytes.fromhex(identifier))


class Identities:
    """One private file per key. The file name is the public key."""

    def __init__(self, directory: Path):
        self.directory = directory

    def load(self, identifier):
        require(HEX.fullmatch(identifier), "Choose an identity first")
        path = self.directory / (identifier + ".json")
        require(path.is_file(), "Unknown identity")
        record = decode(bounded(path, 4096))
        key = PrivateKey(bytes.fromhex(record["secret"]))
        require(public(key) == identifier, "Damaged identity file")
        return record["name"], key

    def list(self):
        return sorted(((self.load(path.stem)[0], path.stem) for path in self.directory.glob("*.json")),
                      key=lambda entry: (entry[0].casefold(), entry[1]))

    def add(self, name, key=None):
        name = name.strip()
        require(NAME.fullmatch(name), "Use a name of up to 32 letters, digits, spaces or dashes")
        require(name.casefold() not in [known.casefold() for known, _ in self.list()],
                "This name is already in use")
        key = key or PrivateKey()
        identifier = public(key)
        path = self.directory / (identifier + ".json")
        require(not path.exists(), "This key has already been imported")
        self.directory.mkdir(parents=True, exist_ok=True)
        self.directory.chmod(0o700)
        # atomic() renames a temporary file that only the owner can read.
        atomic(path, encode(dict(name=name, secret=key.secret.hex())).encode())
        self.activate(identifier)
        return identifier

    def activate(self, identifier):
        self.load(identifier)
        atomic(self.directory / "active", identifier.encode())

    def active(self):
        path = self.directory / "active"
        identifier = bounded(path, 64).decode("ascii") if path.is_file() else ""
        return identifier if (self.directory / (identifier + ".json")).is_file() else ""

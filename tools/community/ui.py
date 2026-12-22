# SPDX-FileCopyrightText: 2026 Ingo Ruhnke
# SPDX-License-Identifier: GPL-3.0-or-later
"""One request from the game's community screen, answered as an s-expression.

The request is read from standard input as key=value lines, so that secret keys
never show up in the process list. The game reads the reply with its own level
parser. Every reply is either (pingus-community (error "...")) or the fields
that belong to the request.
"""

import sys

from identity import bech32, npub, parse_secret
from level import MAX_RAW, require, validate
from protocol import HEX, atomic, bounded, decode, encode, one, read_level, tags
from relay import MAX_MESSAGE, normalize, open_relay

MAX_REQUEST = 16 * 1024


def printable(text, limit=120):
    return "".join(c if c.isprintable() else " " for c in text)[:limit]


def sexp(node):
    if type(node) is bool:
        return "#t" if node else "#f"
    if type(node) is str:
        # Error texts can quote a relay.
        text = printable(node, MAX_MESSAGE)
        return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'
    name, *values = node
    return "(" + " ".join([name, *map(sexp, values)]) + ")"


def reply(*nodes):
    return sexp(["pingus-community", *nodes])


def parse_request(raw):
    require(len(raw) <= MAX_REQUEST, "Request too large")
    result = {}
    for line in raw.decode("utf-8").split("\n"):
        if line:
            key, separator, value = line.partition("=")
            require(separator and key not in result, "Malformed request")
            result[key] = value
    return result


def address(text):
    """Split the NIP-29 host'group form. A bare host is a secure relay."""
    url, _, group = text.strip().partition("'")
    if "://" not in url:
        url = "wss://" + url
    return normalize(url), group


class Interface:
    def __init__(self, library, identities, levels, tls=None):
        self.library = library
        self.identities = identities
        self.levels = levels
        self.tls = tls

    async def handle(self, request):
        handler = getattr(self, "do_" + request.pop("command", ""), None)
        require(handler, "Unknown request")
        return await handler(**request)

    # Identities

    async def do_state(self):
        active = self.identities.active()
        return [["identities", *(["identity", ["id", key], ["name", name], ["npub", npub(key)],
                                  ["active", key == active]] for name, key in self.identities.list())],
                ["groups", *(self.group(record["url"], record["group"], record.get("name", ""))
                             for record in self.library.known())]]

    async def do_create(self, name):
        self.identities.add(name)
        return await self.do_state()

    async def do_import(self, name, secret):
        self.identities.add(name, parse_secret(secret))
        return await self.do_state()

    async def do_activate(self, id):
        self.identities.activate(id)
        return await self.do_state()

    async def do_export(self, id):
        return [["secret", bech32("nsec", self.identities.load(id)[1].secret)]]

    # Reading

    def group(self, url, group, name):
        return ["group", ["relay", url], ["id", group], ["name", printable(name or group)]]

    def describe(self, event, level):
        installed = self.library.installed / (event["id"] + ".pingus")
        return ["level", ["id", event["id"]], ["title", level.title], ["author", level.author],
                ["license", level.license], ["difficulty", one(event, "difficulty")],
                ["publisher", npub(event["pubkey"])], ["installed", installed.is_file()]]

    async def do_groups(self, relay):
        url, wanted = address(relay)
        pinned = self.library.signing_key(url, wanted) if wanted else None
        async with open_relay(url, tls=self.tls, pinned=pinned) as connection:
            if wanted:
                found = [(wanted, tags(await connection.metadata(wanted), "name"))]
            else:
                found = [entry async for entry in connection.groups()]
        return [["groups", *(self.group(url, group, names[0][0] if names and names[0] else "")
                             for group, names in found)]]

    async def do_browse(self, relay, group, name=""):
        pinned = self.library.signing_key(relay, group)
        async with open_relay(relay, tls=self.tls, pinned=pinned) as connection:
            events = await connection.levels(group)
            await self.library.remember(connection, group, printable(name))
        found = []
        skipped = 0
        for event in events:
            try:
                level = read_level(event, group, self.library.data)
            except ValueError as exc:
                print(f"Skipped {event['id']}: {exc}", file=sys.stderr)
                skipped += 1
                continue
            record = dict(url=normalize(relay), group=group, event=event)
            atomic(self.library.previews / (event["id"] + ".json"), encode(record).encode())
            found.append(self.describe(event, level))
        return [["levels", *found], ["skipped", str(skipped)]]

    def cached(self, id):
        require(HEX.fullmatch(id), "Expected full event ID")
        path = self.library.previews / (id + ".json")
        require(path.is_file(), "Level not found. Browse the group again")
        record = decode(bounded(path, 2 * MAX_MESSAGE))
        require(record["event"]["id"] == id, "Damaged cache")
        return record

    async def do_preview(self, id):
        # preview() verifies the signature and validates the level again.
        installed = (self.library.installed / (id + ".json")).is_file()
        record = self.library.record(id) if installed else self.cached(id)
        return [["image", str(self.library.preview(record["event"], record["group"]))]]

    async def do_install(self, id):
        record = self.cached(id)
        return [["path", str(self.library.install(record["event"], record["url"], record["group"]))]]

    async def do_installed(self):
        found = []
        for path in sorted(self.library.installed.glob("*.json")):
            try:
                self.library.local(path.stem)
                record = self.library.record(path.stem)
                level = read_level(record["event"], record["group"], self.library.data)
                found.append(self.describe(record["event"], level))
            except (ValueError, KeyError, OSError) as exc:
                print(f"Skipped {path.stem}: {exc}", file=sys.stderr)
        return [["levels", *sorted(found, key=lambda node: node[2][1].casefold())]]

    async def do_play(self, id):
        return [["path", str(self.library.local(id))]]

    # Publishing

    async def do_drafts(self):
        generated = {self.library.installed.name, "dist"}
        found = sorted(path.relative_to(self.levels) for path in self.levels.rglob("*.pingus"))
        return [["drafts", *(["draft", ["path", str(path)], ["name", str(path.with_suffix(""))]]
                             for path in found if path.parts[0] not in generated)]]

    async def do_check(self, path):
        level = validate(bounded(self.levels / path, MAX_RAW), self.library.data)
        return [["title", level.title], ["author", level.author], ["license", level.license],
                ["sha256", level.checksum]]

    async def do_join(self, relay, group, identity):
        key = self.identities.load(identity)[1]
        pinned = self.library.signing_key(relay, group)
        async with open_relay(relay, key, self.tls, pinned) as connection:
            await connection.join(group)
        return []

    async def do_publish(self, relay, group, identity, path, sha256, difficulty):
        key = self.identities.load(identity)[1]
        level = validate(bounded(self.levels / path, MAX_RAW), self.library.data)
        # Publish what the player has confirmed, not a later edit.
        require(level.checksum == sha256, "The level was changed. Check it again")
        pinned = self.library.signing_key(relay, group)
        async with open_relay(relay, key, self.tls, pinned) as connection:
            return [["id", await connection.publish(group, level, difficulty, [])]]


async def answer(interface, raw, errors):
    try:
        return reply(*await interface.handle(parse_request(raw)))
    except TimeoutError:
        return reply(["error", "The relay did not answer in time"])
    except (*errors, KeyError, TypeError) as exc:
        return reply(["error", str(exc) or type(exc).__name__])

# SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
"""Optional command-line companion for public Pingus level groups."""

import argparse
import asyncio
import getpass
import hashlib
import http.client
import os
import subprocess
import sys
from pathlib import Path

from coincurve import PrivateKey
from websockets.exceptions import WebSocketException

from identity import Identities
from level import MAX_RAW, require, validate
from protocol import DIFFICULTIES, HEX, atomic, bounded, decode, encode, one, read_level, tags
from relay import MAX_MESSAGE, normalize, open_relay
from ui import MAX_REQUEST, Interface, answer

ERRORS = (ValueError, OSError, http.client.HTTPException, WebSocketException)


def directory(kind, default):
    root = Path(os.environ.get("XDG_" + kind + "_HOME", ""))
    return (root if root.is_absolute() else Path.home() / default) / "pingus-0.8"


class Library:
    def __init__(self, data, profile=None):
        self.data = data.resolve()
        self.installed = (profile or directory("DATA", ".local/share")) / "levels/community"
        cache = profile / "cache" if profile else directory("CACHE", ".cache")
        self.previews = cache / "community"
        self.sources = (profile or directory("STATE", ".local/state")) / "community"

    def source_file(self, url, group):
        identifier = hashlib.sha256(encode([normalize(url), group]).encode()).hexdigest()
        return self.sources / (identifier + ".json")

    def source(self, url, group):
        path = self.source_file(url, group)
        return decode(bounded(path, MAX_MESSAGE)) if path.exists() else {}

    def signing_key(self, url, group, supplied=None):
        stored = self.source(url, group).get("identity")
        require(not stored or supplied is None or stored == supplied, "Relay identity changed")
        return stored or supplied

    def known(self):
        """Groups read before, without contacting a relay."""
        found = []
        for path in self.sources.glob("*.json"):
            record = decode(bounded(path, MAX_MESSAGE))
            if self.source_file(record["url"], record["group"]) == path:
                found.append(record)
        return sorted(found, key=lambda record: (record["url"], record["group"]))

    async def remember(self, relay, group, name=""):
        previous = self.source(relay.url, group)
        admins = previous.get("admins", [])
        # Admin lists are optional. Never accept admin keys from a user event.
        records = await relay.query({"authors": [relay.identity], "kinds": [39001],
                                     "#d": [group], "limit": 4})
        if records and tags(records[0], "d") == [[group]]:
            admins = [t[0] for t in tags(records[0], "p") if t and HEX.fullmatch(t[0])][:32]
        record = dict(url=relay.url, group=group, identity=relay.identity, admins=admins,
                      name=name or previous.get("name", ""))
        atomic(self.source_file(relay.url, group), encode(record).encode())

    def preview(self, event, group):
        level = read_level(event, group, self.data)
        self.previews.mkdir(parents=True, exist_ok=True)
        path = self.previews / (event["id"] + ".png")
        level.thumbnail(path)
        return path

    def install(self, event, url, group):
        level = read_level(event, group, self.data)
        base = self.installed / event["id"]
        record = dict(url=normalize(url), group=group, event=event)
        atomic(base.with_suffix(".json"), encode(record).encode())
        atomic(base.with_suffix(".pingus"), level.raw)
        return base.with_suffix(".pingus")

    def record(self, identifier):
        require(HEX.fullmatch(identifier), "Expected full event ID")
        return decode(bounded(self.installed / (identifier + ".json"), 2 * MAX_MESSAGE))

    def local(self, identifier):
        record = self.record(identifier)
        base = self.installed / identifier
        event = record["event"]
        level = read_level(event, record["group"], self.data)
        path = base.with_suffix(".pingus")
        require(event["id"] == identifier and bounded(path, MAX_RAW) == level.raw,
                "Installed level was changed. Save edits under a new name.")
        return path


async def migration_hints(library, url, group, relays, tls=None):
    admins = library.source(url, group).get("admins", [])
    if not admins:
        return
    for target in relays:
        async with open_relay(target, tls=tls) as relay:
            events = await relay.query({"kinds": [10009], "authors": admins, "limit": 50})
            seen = set()
            for event in events:
                if event["pubkey"] in seen:
                    continue
                seen.add(event["pubkey"])
                for hint in tags(event, "group"):
                    if len(hint) >= 2 and hint[0] == group:
                        try:
                            alternate = normalize(hint[1])
                        except ValueError:
                            continue
                        if alternate != normalize(url):
                            print(encode(dict(possible_move_or_fork=alternate, group=group,
                                              admin=event["pubkey"], original=url)))


async def browse(library, url, group, hints, supplied=None):
    try:
        pinned = library.signing_key(url, group, supplied)
        async with open_relay(url, pinned=pinned) as relay:
            events = await relay.levels(group)
            await library.remember(relay, group)
        for event in events:
            try:
                level = read_level(event, group, library.data)
            except ValueError as exc:
                print(f"Skipped {event['id']}: {exc}", file=sys.stderr)
                continue
            print(encode(dict(relay=relay.url, group=group, id=event["id"], author=event["pubkey"],
                              title=level.title, difficulty=one(event, "difficulty"), license=level.license)))
    except ERRORS as exc:
        print(f"Cannot browse {url!r} {group!r}: {exc}", file=sys.stderr)
        await migration_hints(library, url, group, hints)
        return False
    await migration_hints(library, url, group, hints)
    return True


def launch(args, path, edit=False):
    command = [args.binary, "--datadir", str(args.data.resolve())]
    if args.userdir:
        command.extend(["--userdir", str(args.userdir.resolve())])
    if edit:
        command.append("--editor")
    subprocess.run([*command, str(path.resolve())], check=True)


async def run(args):
    library = Library(args.data, args.userdir)
    if args.command == "ui":
        root = args.userdir or directory("DATA", ".local/share")
        interface = Interface(library, Identities(root / "identities"), root / "levels")
        print(await answer(interface, sys.stdin.buffer.read(MAX_REQUEST + 1), ERRORS))
    elif args.command == "play":
        launch(args, library.local(args.id))
    elif args.command == "installed":
        for path in sorted(library.installed.glob("*.json")):
            library.local(path.stem)
            record = decode(bounded(path, 2 * MAX_MESSAGE))
            print(encode(dict(id=path.stem, title=one(record["event"], "title"),
                              group=record["group"], relay=record["url"])))
    elif args.command == "groups":
        async with open_relay(args.relay, pinned=args.relay_key) as relay:
            async for group, names in relay.groups():
                print(encode(dict(relay=relay.url, identity=relay.identity, group=group, names=names)))
    elif args.command == "browse":
        require(len(args.also) < 8 and len(args.hints) <= 8, "At most eight sources and hint relays")
        success = await asyncio.gather(
            browse(library, args.relay, args.group, args.hints, args.relay_key),
            *(browse(library, url, group, args.hints) for url, group in args.also))
        require(all(success), "Some sources could not be read")
    elif args.command in ("install", "preview"):
        pinned = library.signing_key(args.relay, args.group, args.relay_key)
        async with open_relay(args.relay, pinned=pinned) as relay:
            events = await relay.levels(args.group, args.id)
            require(len(events) == 1, "Level not found")
            await library.remember(relay, args.group)
        if args.command == "install":
            print(library.install(events[0], args.relay, args.group))
        else:
            print(library.preview(events[0], args.group))
    else:
        url = normalize(args.relay)
        if args.command == "edit":
            launch(args, args.file, edit=True)
        level = validate(bounded(args.file, MAX_RAW), library.data)
        pinned = library.signing_key(url, args.group, args.relay_key)
        async with open_relay(url, pinned=pinned) as relay:
            await relay.metadata(args.group)
            await library.remember(relay, args.group)
        print(encode(dict(title=level.title, license=level.license, sha256=level.checksum,
                          relay=url, identity=relay.identity, group=args.group)))
        require(sys.stdin.isatty() and input("Type publish to share this level publicly: ") == "publish",
                "Publication cancelled")
        secret = getpass.getpass("Signing key (64 hex digits): ")
        require(HEX.fullmatch(secret), "Invalid secret key")
        key = PrivateKey(bytes.fromhex(secret))
        del secret
        async with open_relay(url, key, pinned=relay.identity) as authenticated:
            print(await authenticated.publish(args.group, level, args.difficulty, args.tag, args.prior))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data", type=Path, default=Path("data"))
    parser.add_argument("--binary", default="pingus")
    parser.add_argument("--userdir", type=Path)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("ui", help="Answer one request of the game's community screen")
    commands.add_parser("installed", help="List installed levels offline")
    commands.add_parser("play", help="Play an installed level offline").add_argument("id")
    remote = argparse.ArgumentParser(add_help=False)
    remote.add_argument("relay")
    remote.add_argument("--relay-key", metavar="PUBLIC_KEY",
                        help="Expected 64-digit hex group signing key for the primary relay")
    commands.add_parser("groups", parents=[remote], help="Discover public groups")
    for action in ("browse", "preview", "install", "publish", "edit"):
        sub = commands.add_parser(action, parents=[remote])
        sub.add_argument("group")
        if action == "browse":
            sub.add_argument("--also", nargs=2, metavar=("RELAY", "GROUP"), action="append", default=[])
            sub.add_argument("--hints", metavar="RELAY", action="append", default=[])
        elif action in ("preview", "install"):
            sub.add_argument("id")
        else:
            sub.add_argument("file", type=Path)
            sub.add_argument("--difficulty", choices=DIFFICULTIES, required=True)
            sub.add_argument("--tag", action="append", default=[])
            sub.add_argument("--prior")
    try:
        args = parser.parse_args()
        if getattr(args, "relay_key", None) is not None:
            require(HEX.fullmatch(args.relay_key), "Invalid relay public key")
        asyncio.run(run(args))
    except (*ERRORS, subprocess.CalledProcessError, EOFError, KeyboardInterrupt) as exc:
        parser.exit(1, f"pingus-community: {exc}\n")


if __name__ == "__main__":
    main()

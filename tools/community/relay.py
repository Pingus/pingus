# SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
"""One explicitly selected relay and its NIP-29 public groups."""

import asyncio
import http.client
import re
import secrets
from contextlib import asynccontextmanager
from urllib.parse import urlsplit

from coincurve import PrivateKey
from websockets.asyncio.client import connect

from level import require
from protocol import FORMAT, HEX, check_group, decode, encode, make_level, one, sign, tags, verified

MAX_MESSAGE = 128 * 1024


def normalize(url):
    require(len(url) <= 512 and url.isascii() and re.fullmatch(r"wss://[a-zA-Z0-9.:-]+(?:/[\w./~-]*)?", url),
            "Use a wss:// relay without credentials, query or fragment")
    parsed = urlsplit(url)
    require(parsed.hostname and parsed.port != 0 and not set(parsed.path.split("/")) & {".", ".."},
            "Invalid relay address")
    port = f":{parsed.port}" if parsed.port and parsed.port != 443 else ""
    return f"wss://{parsed.hostname}{port}{parsed.path.rstrip('/')}"


def information(url, tls):
    parsed = urlsplit(url)
    connection = http.client.HTTPSConnection(parsed.hostname, parsed.port, timeout=8, context=tls)
    try:
        connection.request("GET", parsed.path or "/", headers={"Accept": "application/nostr+json"})
        response = connection.getresponse()
        require(response.status == 200, f"NIP-11 returned HTTP {response.status}")
        body = response.read(MAX_MESSAGE + 1)
        require(len(body) <= MAX_MESSAGE, "Oversized relay information")
        info = decode(body.decode("utf-8"))
        require(isinstance(info, dict) and isinstance(info.get("supported_nips"), list)
                and 29 in info["supported_nips"], "Relay does not advertise NIP-29")
        require(isinstance(info.get("limitation", {}), dict), "Invalid relay limits")
        return info
    finally:
        connection.close()


class DirectConnection(connect):
    def process_redirect(self, exc):
        # The WebSocket and NIP-11 identity must come from the same origin.
        return exc


@asynccontextmanager
async def open_relay(url, key=None, tls=None, pinned=None):
    url = normalize(url)
    async with asyncio.timeout(30):
        info = await asyncio.to_thread(information, url, tls)
        # NIP-11 pubkey identifies the administrator. It cannot authorize
        # group metadata on behalf of a relay that omits its self key.
        identity = info.get("self", pinned)
        require(isinstance(identity, str) and HEX.fullmatch(identity),
                "Missing or invalid NIP-11 self key. For an omitted key, supply a verified --relay-key")
        require(pinned is None or pinned == identity, "Relay identity changed")
        async with DirectConnection(url, ssl=tls or True, proxy=None, max_size=MAX_MESSAGE,
                                    compression=None, open_timeout=8, close_timeout=2) as socket:
            yield Relay(url, socket, identity, info.get("limitation", {}), key)


class Relay:
    def __init__(self, url, socket, identity, limits, key=None):
        self.url = url
        self.socket = socket
        self.identity = identity
        self.limits = limits
        self.key = key
        self.challenge = None
        self.authenticated = False

    async def send(self, message):
        encoded = encode(message)
        size = len(encoded.encode())
        require(size <= MAX_MESSAGE, "Message too large")
        self.check_limit("max_message_length", size)
        if message[0] in ("EVENT", "AUTH"):
            self.check_limit("max_event_tags", len(message[1]["tags"]))
            self.check_limit("max_content_length", len(message[1]["content"]))
        await self.socket.send(encoded)

    def check_limit(self, name, measured):
        limit = self.limits.get(name)
        require(limit is None or (type(limit) is int and measured <= limit), f"Relay limit: {name}")

    async def messages(self):
        for _ in range(256):
            raw = await self.socket.recv()
            require(isinstance(raw, str), "Expected text frame")
            message = decode(raw)
            require(isinstance(message, list) and len(message) >= 2, "Invalid relay frame")
            if message[0] == "AUTH":
                require(type(message[1]) is str and 0 < len(message[1]) <= 1024, "Invalid challenge")
                self.challenge = message[1]
            elif message[0] == "NOTICE":
                raise ValueError(f"Relay notice: {ascii(message[1])[:256]}")
            else:
                yield message
        raise ValueError("Too many relay frames")

    async def acknowledge(self, verb, event):
        await self.send([verb, event])
        async for message in self.messages():
            if message[:2] == ["OK", event["id"]]:
                require(len(message) == 4 and type(message[2]) is bool and type(message[3]) is str,
                        "Malformed acknowledgement")
                if message[2]:
                    return
                if verb == "EVENT" and message[3].startswith("auth-required:") and not self.authenticated:
                    await self.authenticate()
                    return await self.acknowledge(verb, event)
                raise ValueError(f"Relay rejected {verb}: {ascii(message[3])[:256]}")

    async def authenticate(self):
        require(self.challenge, "Relay requested authentication without a NIP-42 challenge")
        # Some public groups require an authenticated socket even for REQ.
        # Keep a disposable read identity separate from the publishing key.
        event = sign(self.key or PrivateKey(), 22242,
                     [["relay", self.url], ["challenge", self.challenge]])
        await self.acknowledge("AUTH", event)
        self.authenticated = True

    async def query(self, query):
        subscription = secrets.token_hex(6)
        await self.send(["REQ", subscription, query])
        result = {}
        async for message in self.messages():
            if message[1] != subscription:
                continue
            if message[0] == "EOSE":
                await self.send(["CLOSE", subscription])
                return sorted(result.values(), key=lambda event: (-event["created_at"], event["id"]))
            if message[0] == "CLOSED":
                reason = message[2] if len(message) > 2 else ""
                if str(reason).startswith("auth-required:") and not self.authenticated:
                    await self.authenticate()
                    return await self.query(query)
                raise ValueError(f"Subscription closed: {ascii(reason)[:256]}")
            if message[0] != "EVENT" or len(message) != 3 or not verified(message[2]):
                continue
            event = message[2]
            # Relays can return valid signatures for events outside the filter.
            if any(field in query and event[key] not in query[field]
                   for key, field in (("id", "ids"), ("pubkey", "authors"), ("kind", "kinds"))):
                continue
            if any(not any(t and t[0] in values for t in tags(event, field[1:]))
                   for field, values in query.items() if field.startswith("#")):
                continue
            result[event["id"]] = event
            require(len(result) <= query["limit"], "Relay exceeded query limit")

    async def metadata(self, group, kind=39000):
        require(type(group) is str and 0 < len(group) <= 128 and group.isprintable(), "Invalid group")
        events = await self.query({"authors": [self.identity], "kinds": [kind], "#d": [group], "limit": 4})
        require(events and one(events[0], "d") == group, "No relay-signed group metadata")
        if kind == 39000:
            check_group(events[0], self.identity, group)
        return events[0]

    async def groups(self):
        seen = set()
        for event in await self.query({"authors": [self.identity], "kinds": [39000], "limit": 50}):
            try:
                group = one(event, "d")
                if group in seen:
                    continue
                seen.add(group)
                check_group(event, self.identity, group)
                yield group, tags(event, "name")
            except ValueError:
                continue

    async def levels(self, group, identifier=None):
        await self.metadata(group)
        query = {"kinds": [9], "#h": [group], "#t": [FORMAT], "limit": 50}
        if identifier:
            require(HEX.fullmatch(identifier), "Expected full event ID")
            query.update(ids=[identifier], limit=1)
        return await self.query(query)

    async def join(self, group):
        """Ask for membership. Open groups accept this without a moderator."""
        require(self.key, "Missing signing key")
        await self.metadata(group)
        if self.challenge and not self.authenticated:
            await self.authenticate()
        try:
            await self.acknowledge("EVENT", sign(self.key, 9021, [["h", group]]))
        except ValueError as exc:
            # The relay's prefix for somebody who is a member already.
            if "duplicate:" not in str(exc):
                raise

    async def publish(self, group, level, difficulty, labels, prior=None):
        require(self.key, "Missing signing key")
        metadata = await self.metadata(group)
        if tags(metadata, "restricted"):
            members = await self.metadata(group, 39002)
            author = self.key.public_key_xonly.format().hex()
            require(any(t and t[0] == author for t in tags(members, "p")), "Membership required. Join the group first")
        timeline = await self.query({"#h": [group], "limit": 50})
        timeline = [event for event in timeline if tags(event, "h") == [[group]]]
        event = make_level(self.key, group, level, difficulty, labels, prior, timeline)
        if self.challenge and not self.authenticated:
            await self.authenticate()
        await self.acknowledge("EVENT", event)
        return event["id"]

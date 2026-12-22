# SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later

import base64
import contextlib
import io
import os
import ssl
import subprocess
import tempfile
import unittest
import zlib
from pathlib import Path

from coincurve import PrivateKey
from websockets.asyncio.server import serve

from community import ERRORS, Library, migration_hints
from identity import Identities, npub, parse_secret, public
from level import MAX_RAW, pack, unpack, validate
from protocol import check_group, decode, encode, make_level, one, read_level, sign, tags, verified
from relay import open_relay
from ui import Interface, address, answer, sexp

DATA = Path(os.environ.get("TEST_DATA", "data"))
SAMPLE = DATA / "levels/tutorial/basher-tutorial-grumbel.pingus"
GROUP = "pingus-test"


class LevelTests(unittest.TestCase):
    def test_tutorial_round_trips(self):
        key = PrivateKey()
        paths = list((DATA / "levels/tutorial").glob("*.pingus"))
        self.assertGreater(len(paths), 20)
        for path in paths:
            with self.subTest(path=path):
                level = validate(path.read_bytes(), DATA)
                event = make_level(key, GROUP, level, "easy", ["tutorial"], "a" * 64, [])
                self.assertEqual(read_level(event, GROUP, DATA).raw, level.raw)
                self.assertEqual(one(event, "revision"), "a" * 64)

    def test_size_and_structure_limits(self):
        raw = SAMPLE.read_bytes()
        for change in (raw.replace(b"1920 1200", b"8192 8192"), raw.replace(b"(version 3)", b"(version 4)"),
                       raw.replace(b"textures/blueflame", b"textures/../textures/blueflame"),
                       raw.replace(b"textures/blueflame", b"textures/notfound"),
                       raw.replace(b"(owner-id 0)", b"(owner-id 8)"),
                       raw.replace(b"(time -1)", b"(time -1)(time -1)"),
                       raw.replace(b"(objects", b"(objects " + b"(spike (position 5 5 0))" * 2050),
                       raw + b"()", b"(" * 10000, b"\xff", b"z" * (MAX_RAW + 1)):
            with self.assertRaises(ValueError):
                validate(change, DATA)
        bomb = zlib.compress(b"x" * (MAX_RAW + 1))
        for bad in (bomb, zlib.compress(raw) + b"x", zlib.compress(raw)[:-1], b"bad"):
            with self.assertRaises(ValueError):
                unpack(base64.b64encode(bad))
        self.assertEqual(unpack(pack(raw)), raw)

    def test_untrusted_signed_metadata(self):
        key = PrivateKey()
        level = validate(SAMPLE.read_bytes(), DATA)
        event = make_level(key, GROUP, level, "easy", [], None, [])
        self.assertFalse(verified(dict(event, content="changed")))
        with self.assertRaises(ValueError):
            read_level(event, "elsewhere", DATA)
        for field in ("assets", "license", "title", "x", "pingus"):
            altered = [[field, "invalid"] if t[0] == field else t for t in event["tags"]]
            with self.assertRaises(ValueError):
                read_level(sign(key, 9, altered), GROUP, DATA)
        for extra in ([["private"]], [["supported_kinds", "11"]], [["d", "other"]]):
            meta = sign(key, 39000, [["d", GROUP], *extra])
            with self.assertRaises(ValueError):
                check_group(meta, meta["pubkey"], GROUP)
        with self.assertRaises(ValueError):
            decode('{"self":"1","self":"2"}')


class IdentityTests(unittest.TestCase):
    def test_nip19_vectors(self):
        self.assertEqual(npub("7e7e9c42a91bfef19fa929e5fda1b72e0ebc1a4c1141673e2794234d86addf4e"),
                         "npub10elfcs4fr0l0r8af98jlmgdh9c8tcxjvz9qkw038js35mp4dma8qzvjptg")
        nsec = "nsec1vl029mgpspedva04g90vltkh6fvh240zqtv9k0t9af8935ke9laqsnlfe5"
        secret = "67dea2ed018072d675f5415ecfaed7d2597555e202d85b3d65ea4e58d2d92ffa"
        for text in (nsec, nsec.upper(), secret, f" {nsec}\n"):
            self.assertEqual(parse_secret(text).secret.hex(), secret)
        for bad in ("", nsec[:-1] + "q", nsec[:-1], nsec.replace("nsec", "npub"), "0" * 64, "Nsec" + nsec[4:]):
            with self.assertRaises(ValueError) as caught:
                parse_secret(bad)
            self.assertFalse(bad and bad in str(caught.exception))

    def test_store(self):
        with tempfile.TemporaryDirectory() as root:
            store = Identities(Path(root) / "identities")
            self.assertEqual((store.list(), store.active()), ([], ""))
            first = store.add("Jörg")
            key = PrivateKey()
            second = store.add("beta 2", key)
            self.assertEqual(second, public(key))
            self.assertEqual(store.active(), second)
            store.activate(first)
            self.assertEqual(store.active(), first)
            self.assertEqual(store.list(), [("beta 2", second), ("Jörg", first)])
            self.assertEqual(store.load(second)[1].secret, key.secret)
            self.assertEqual(store.directory.stat().st_mode & 0o777, 0o700)
            for path in store.directory.iterdir():
                self.assertEqual(path.stat().st_mode & 0o777, 0o600)
            for name, imported in (("beta 2", None), ("BETA 2", None), ("other", key), ("", None),
                                   ("../x", None), ("a" * 33, None), ("a\nb", None)):
                with self.assertRaises(ValueError):
                    store.add(name, imported)
            for identifier in ("", "0" * 64, "../active"):
                with self.assertRaises(ValueError):
                    store.activate(identifier)

    def test_reply_and_address(self):
        self.assertEqual(sexp(["a", ["b", 'x"\\\n(y'], ["c", True]]), '(a (b "x\\"\\\\ (y") (c #t))')
        self.assertEqual(address("relay.example'abc"), ("wss://relay.example", "abc"))
        self.assertEqual(address(" wss://relay.example/ "), ("wss://relay.example", ""))
        with self.assertRaises(ValueError):
            address("ws://relay.example")


class TestRelay:
    """Independent TLS endpoint with deliberately unfiltered query responses."""

    def __init__(self, member):
        self.key = PrivateKey()
        self.identity = self.key.public_key_xonly.format().hex()
        self.advertise_self = True
        self.limits = {}
        self.reject = False
        self.joinable = True
        self.auths = 0
        self.require_read_auth = False
        self.authors = set()
        self.events = [
            sign(self.key, 39000, [["d", GROUP], ["restricted"], ["supported_kinds", "9"]]),
            sign(self.key, 39001, [["d", GROUP], ["p", member]]),
            sign(self.key, 39002, [["d", GROUP], ["p", member]]),
            *(sign(self.key, 9, [["h", GROUP]], str(i)) for i in range(3)),
        ]

    def information(self, connection, request):
        if request.headers.get("Accept") == "application/nostr+json":
            info = {"pubkey": self.identity, "supported_nips": [29, 42], "limitation": self.limits}
            if self.advertise_self:
                info["self"] = self.identity
            return connection.respond(200, encode(info))

    async def handle(self, socket):
        await socket.send(encode(["AUTH", "challenge"]))
        authenticated = None
        async for message in socket:
            verb, payload, *_ = decode(message)
            if verb == "REQ":
                if self.require_read_auth and not authenticated:
                    await socket.send(encode(["CLOSED", payload, "auth-required: authenticate first"]))
                    continue
                for event in self.events:
                    await socket.send(encode(["EVENT", payload, event]))
                await socket.send(encode(["EOSE", payload]))
            elif verb == "AUTH":
                if (verified(payload) and payload["kind"] == 22242 and one(payload, "relay") == self.url
                        and one(payload, "challenge") == "challenge"):
                    authenticated = payload["pubkey"]
                    self.authors.add(authenticated)
                    self.auths += 1
                await socket.send(encode(["OK", payload["id"], bool(authenticated), ""]))
            elif verb == "EVENT":
                ok = bool(verified(payload) and authenticated == payload["pubkey"] and not self.reject)
                if ok and payload["kind"] == 9021:
                    members = tags(self.events[2], "p")
                    if [payload["pubkey"]] in members or not self.joinable:
                        reason = "duplicate: already a member" if self.joinable else "blocked: closed"
                        await socket.send(encode(["OK", payload["id"], False, reason]))
                        continue
                    self.events[2] = sign(self.key, 39002, [["d", GROUP], *(["p", *m] for m in members),
                                                            ["p", payload["pubkey"]]])
                elif ok:
                    self.events.append(payload)
                await socket.send(encode(["OK", payload["id"], ok, "" if ok else "restricted: denied"]))


class RelayTests(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.temp = self.enterContext(tempfile.TemporaryDirectory())
        root = Path(self.temp)
        self.library = Library(DATA, root / "profile")
        self.level = validate(SAMPLE.read_bytes(), DATA)
        cert, key = root / "cert.pem", root / "key.pem"
        subprocess.run(["openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1",
                        "-nodes", "-days", "1", "-subj", "/CN=localhost", "-addext", "subjectAltName=IP:127.0.0.1",
                        "-keyout", key, "-out", cert], check=True, stderr=subprocess.PIPE)
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(cert, key)
        self.tls = ssl.create_default_context(cafile=str(cert))
        self.key = PrivateKey()
        self.a, self.b = (TestRelay(self.key.public_key_xonly.format().hex()) for _ in range(2))
        for relay in (self.a, self.b):
            server = await self.enterAsyncContext(serve(relay.handle, "127.0.0.1", 0, ssl=context,
                                                       process_request=relay.information))
            relay.url = f"wss://127.0.0.1:{server.sockets[0].getsockname()[1]}"

    async def test_publish_browse_preview_install_and_fork(self):
        async with open_relay(self.a.url, self.key, self.tls) as relay:
            identifier = await relay.publish(GROUP, self.level, "medium", ["snow"])
        self.assertEqual(self.a.auths, 1)
        async with open_relay(self.a.url, tls=self.tls) as relay:
            self.assertEqual([g async for g, _ in relay.groups()], [GROUP])
            events = await relay.levels(GROUP, identifier)
            await self.library.remember(relay, GROUP)
            self.assertEqual(len(events), 1)
            event = events[0]
            self.assertEqual(len(tags(event, "previous")[0]), 3)
            preview = self.library.preview(event, GROUP)
            self.assertTrue(preview.read_bytes().startswith(b"\x89PNG"))
            path = self.library.install(event, relay.url, GROUP)
            preview.unlink()
        self.assertEqual(self.a.auths, 1)
        self.assertEqual(path, self.library.local(identifier))
        self.assertEqual(path.read_bytes(), SAMPLE.read_bytes())
        path.write_bytes(b"edited")
        with self.assertRaises(ValueError):
            self.library.local(identifier)
        async with open_relay(self.b.url, self.key, self.tls) as relay:
            self.assertFalse(await relay.levels(GROUP))
            await relay.publish(GROUP, self.level, "hard", [])
            await self.library.remember(relay, GROUP)
        self.assertNotEqual(self.library.source(self.a.url, GROUP), self.library.source(self.b.url, GROUP))
        self.b.events.append(sign(self.key, 10009, [["group", GROUP, self.b.url]]))
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            await migration_hints(self.library, self.a.url, GROUP, [self.b.url], tls=self.tls)
        self.assertEqual(decode(output.getvalue())["possible_move_or_fork"], self.b.url)

    async def test_game_interface(self):
        root = Path(self.temp)
        levels = root / "profile/levels"
        (levels / "mine").mkdir(parents=True)
        draft = levels / "mine/draft.pingus"
        draft.write_bytes(SAMPLE.read_bytes())
        interface = Interface(self.library, Identities(root / "profile/identities"), levels, self.tls)

        async def ask(command, **fields):
            lines = [f"{key}={value}\n" for key, value in dict(command=command, **fields).items()]
            return await answer(interface, "".join(lines).encode(), ERRORS)

        self.assertEqual(await ask("state"), "(pingus-community (identities) (groups))")
        self.assertIn('(name "Tux")', await ask("create", name="Tux"))
        identity = interface.identities.active()
        self.assertIn('(secret "nsec1', await ask("export", id=identity))
        where = dict(relay=self.a.url, group=GROUP)
        self.assertIn(f'(id "{GROUP}")', await ask("groups", relay=self.a.url))
        self.assertIn(f'(id "{GROUP}")', await ask("groups", relay=f"{self.a.url}'{GROUP}"))
        self.assertIn("(levels)", await ask("browse", name="Snowy", **where))
        self.assertIn('(name "Snowy")', await ask("state"))

        self.assertIn('(path "mine/draft.pingus")', await ask("drafts"))
        self.assertIn(f'(sha256 "{self.level.checksum}")', await ask("check", path="mine/draft.pingus"))
        publish = dict(where, identity=identity, path="mine/draft.pingus",
                       sha256=self.level.checksum, difficulty="easy")
        self.assertIn("Join the group first", await ask("publish", **publish))
        for _ in range(2):
            self.assertEqual(await ask("join", identity=identity, **where), "(pingus-community)")
        self.assertIn("changed", await ask("publish", **dict(publish, sha256="0" * 64)))
        self.assertRegex(await ask("publish", **publish), r'\(id "[0-9a-f]{64}"\)')
        self.a.joinable = False
        self.assertIn("blocked: closed", await ask("join", identity=identity, **where))

        identifier = self.a.events[-1]["id"]
        self.assertEqual(self.a.events[-1]["pubkey"], identity)
        self.assertIn("(installed #f)", await ask("browse", **where))
        # Everything after browsing works from the signed cached event.
        self.a.reject = True
        self.assertIn(identifier + ".png", await ask("preview", id=identifier))
        self.assertIn(identifier + ".pingus", await ask("install", id=identifier))
        self.assertIn("(installed #t)", await ask("installed"))
        self.assertIn(identifier + ".pingus", await ask("play", id=identifier))
        self.assertNotIn(identifier, await ask("drafts"))
        self.assertIn("Unknown request", await ask("nonsense"))
        self.assertIn("(error", await ask("preview", id="../x"))
        self.assertIn("(error", await answer(interface, b"command", ERRORS))

    async def test_read_auth_uses_a_fresh_identity_per_connection(self):
        self.a.require_read_auth = True
        for _ in range(2):
            async with open_relay(self.a.url, tls=self.tls) as relay:
                await relay.metadata(GROUP)
                self.assertEqual(await relay.levels(GROUP), [])
                with self.assertRaisesRegex(ValueError, "Missing signing key"):
                    await relay.publish(GROUP, self.level, "medium", [])
        self.assertEqual(self.a.auths, 2)
        self.assertEqual(len(self.a.authors), 2)
        self.assertNotIn(self.key.public_key_xonly.format().hex(), self.a.authors)
        self.assertEqual(len(self.a.events), 6)

    async def test_missing_self_requires_a_trusted_key(self):
        self.a.advertise_self = False
        url = self.a.url
        with self.assertRaisesRegex(ValueError, "self key"):
            async with open_relay(url, tls=self.tls):
                self.fail("An administrator key alone cannot identify the relay")
        async with open_relay(url, tls=self.tls, pinned=self.b.identity) as relay:
            with self.assertRaisesRegex(ValueError, "No relay-signed"):
                await relay.metadata(GROUP)
        async with open_relay(url, tls=self.tls, pinned=self.a.identity) as relay:
            self.assertEqual([g async for g, _ in relay.groups()], [GROUP])
            await relay.metadata(GROUP)
            await self.library.remember(relay, GROUP)
        self.assertEqual(self.library.signing_key(url, GROUP), self.a.identity)
        self.assertIsNone(self.library.signing_key(self.b.url, GROUP))
        with self.assertRaisesRegex(ValueError, "identity changed"):
            self.library.signing_key(url, GROUP, self.b.identity)

    async def test_membership_identity_limits_and_rejection(self):
        with self.assertRaisesRegex(ValueError, "identity changed"):
            async with open_relay(self.a.url, tls=self.tls, pinned=self.b.identity):
                self.fail("Unexpected connection")
        async with open_relay(self.a.url, PrivateKey(), self.tls) as relay:
            with self.assertRaisesRegex(ValueError, "Membership"):
                await relay.publish(GROUP, self.level, "medium", [])
        self.a.limits["max_message_length"] = 1024
        async with open_relay(self.a.url, self.key, self.tls) as relay:
            with self.assertRaisesRegex(ValueError, "max_message"):
                await relay.publish(GROUP, self.level, "medium", [])
        self.a.limits.clear()
        self.a.reject = True
        async with open_relay(self.a.url, self.key, self.tls) as relay:
            with self.assertRaisesRegex(ValueError, "denied"):
                await relay.publish(GROUP, self.level, "medium", [])
        self.assertEqual(len(self.a.events), 6)


if __name__ == "__main__":
    unittest.main()

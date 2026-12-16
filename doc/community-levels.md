# Community levels over Nostr

`pingus-community` is an optional desktop command-line prototype. It
runs separately from the game and editor. You choose the relay and group.
There is no default relay, central account service or background sync.

## Browse and play

Run these commands from a checkout. Replace the example relay, group and
event ID with values from a public group that accepts Pingus levels.

```sh
nix build .#pingus-community
relay=wss://relay.example
group=puzzles
result/bin/pingus-community groups "$relay"
result/bin/pingus-community browse "$relay" "$group"
result/bin/pingus-community preview "$relay" "$group" "$event_id"
result/bin/pingus-community install "$relay" "$group" "$event_id"
result/bin/pingus-community installed
result/bin/pingus-community play "$event_id"
```

Browsing requires no personal key. If a relay requires authentication
for public reads, the client answers its NIP-42 challenge with a fresh
key for that connection. It discards this key and cannot use it to
publish a level. Relays that only allow specific accounts can still
deny access. Each result includes a full event ID and the signing
public key. Preview prints the path to a locally generated PNG
terrain overview. The yellow dots mark entrances and green dots mark
exits. It omits animations, decorations and trap effects.

Installation saves the signed event, its source and the level under
`$XDG_DATA_HOME/pingus-0.8/levels/community/`. The last two commands
work offline. Play checks the signed event and the installed file again.
Save edited copies under a different name. Removing thumbnails under
`$XDG_CACHE_HOME/pingus-0.8/community/` leaves installed levels intact.
Use `--userdir DIR` before the command for a self-contained profile.

Group identity includes both the relay URL and the group ID. Add
`--also wss://second.example puzzles` to browse both independently.
The tool pins a group's relay key after successful discovery of its
metadata and records relay-signed admin keys under
`$XDG_STATE_HOME/pingus-0.8/community/`. If a relay changes keys, verify
the change independently before removing the corresponding source
record. Supply `--hints wss://directory.example` to look for signed
[group lists](https://github.com/nostr-protocol/nips/blob/master/51.md)
from those admins, including when the original relay is unreachable.
Possible moves and forks are reported without following them. Choose
the other URL explicitly to start using it. No directory is contacted
unless you name one.

Some relays omit their own signing key from their NIP-11 document.
If you have independently verified the public key used to sign group
metadata, pass it explicitly as 64 lowercase hexadecimal digits.

```sh
result/bin/pingus-community groups "$relay" --relay-key "$public_key"
result/bin/pingus-community browse "$relay" "$group" --relay-key "$public_key"
```

The option applies only to the primary relay. A successful group lookup
pins the key for subsequent requests to that group, including `--also`.
The supplied key must agree with any saved key and advertised `self`.
The NIP-11 `pubkey` field identifies the administrator. The client never
automatically trusts that field for group signatures.

## Share a level

Choose a group that wants level posts. To edit an existing file, save it
in place and close the editor. The following command opens the editor
first, then offers to publish the saved file.

```sh
result/bin/pingus-community edit "$relay" "$group" ./my-level.pingus --difficulty easy --tag snow
```

Use `publish` instead of `edit` for an already saved file. Difficulty
can be `easy`, `medium`, `hard` or `expert`. Repeat `--tag` up to eight
times. Use `--prior EVENT_ID` to refer to an earlier revision.

**Publishing is public.** Check the file, author credit, license, checksum,
relay and group before typing `publish`. The prototype asks for a 64-digit
hex secret at a hidden terminal prompt. Use a dedicated test key. The
tool signs locally and does not save the key. It has no hardware signer,
key vault or guaranteed erasure of Python process memory. A relay can
require membership, authentication or other conditions. A successful
command prints the event ID after the relay acknowledges it. Rejection
leaves the local file intact.

## Format and limits

The prototype uses [NIP-29](https://github.com/nostr-protocol/nips/blob/master/29.md)
and [kind 9](https://github.com/nostr-protocol/nips/blob/master/C7.md).
The message text is a readable summary. The signed tags carry the
`h` group, `t=pingus-level-v1`, title, license, difficulty, SHA-256
`x` checksum, `assets=pingus-0.8`, optional tags and prior revision.
The `pingus` tag contains version `1`, encoding `zlib+base64` and the
encoded level. The event public key identifies the publisher. This
format is experimental. Use dedicated groups to avoid sending large
payloads into ordinary chat.

The client checks the relay's [NIP-11](https://github.com/nostr-protocol/nips/blob/master/11.md)
`self` key over HTTPS when supplied, verifies event IDs and Schnorr signatures, and
checks the relay's group metadata, supported kinds and size limits. A
restricted group requires a signed member list including the author.
Publication includes up to three recent non-self references from the
group and handles [NIP-42](https://github.com/nostr-protocol/nips/blob/master/42.md)
challenges. The relay decides whether a post is accepted. Private groups,
join requests, external assets and unauthenticated WebSockets are outside
this prototype.

Only a subset of version 3 editor files is accepted. Limits include
64 KiB compressed, 512 KiB expanded, 2048 objects, 256 Pingus and
8,388,608 level pixels. The validator checks bundled images, music,
entrance prefabs, action counts, object fields and resource paths.
Unsupported objects are rejected before launching the game. Signature
verification establishes authorship of the event. It cannot guarantee
the quality or solvability of a level.

## Implementation and tests

Xanatoo's relay client currently includes document rendering, store,
network and TLS code. Its verification and signing code also depends on
its JSON and crypto support. Sharing those sources directly would add
application dependencies to the game. The standalone client uses
Python's asynchronous I/O, websockets, coincurve (libsecp256k1) and
Pillow, pinned through the flake. A future shared library could expose
verified events, identity and group operations independently of either UI.

The package build runs the tutorial corpus and two independent local TLS
test servers with temporary keys. Tests cover authentication, rejection,
size and membership limits, changed identities, forks, migration hints,
invalid signatures, damaged levels and offline installation. No external
relay is needed.

### Public discovery checks

On 2026-12-16 the packaged client verified 12 public groups on
`wss://pyramid.fiatjaf.com` and 13 on `wss://spatia-arcana.com`. Their
NIP-11 documents identified [Pyramid](https://github.com/fiatjaf/pyramid)
versions 1.5.0 and 1.4.5 respectively. These counts can change. Neither
relay is a default or a designated destination for Pingus posts.

A read-only `browse` on Pyramid verified the group metadata and saved
the relay identity in a temporary profile. The level filter returned
zero results. This checks discovery and filtering on two deployments
of one implementation. The [groups-relay](https://github.com/max21dev/groups-relay)
public endpoint failed its TLS handshake.

The [Obelisk](https://obelisk.ar/guides/web-of-trust) relays advertised
`groups_relay` 0.1.0 without a `self` field. On `public.obelisk.ar`
a disposable read identity completed authentication, then the relay
denied the subscription because it requires an approved key. No group
key was saved. Successful discovery on a second implementation and
exchanging levels with a consenting public group remain open.

Curated lists should refer to signed event IDs and retain relay context.
Ratings and comments need group moderation and filtering before display.
Solution demos should carry a level checksum and pass the headless replay
checks before being labeled as solutions. Keep these out of the first
format until it has been tested with independent relay implementations.

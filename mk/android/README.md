# Android packaging

- **`app/`** — AndroidManifest, `res/`, `jni/` (game-specific `Android.mk`).
- **`scripts/`** — build recipes (SDL ndk-build, APK package); usable outside Nix with a normal SDK.
- **`keystore/`** — signing keystore (`debug.keystore` by default).

Nix glue: `nix/android.nix`. Flake: `appDir = ./mk/android/app`.

Preferred: `nix build .#pingus-android`

When running `scripts/build-apk.sh` outside Nix, set `STB_INCLUDE_DIR`
to the directory containing `stb_truetype.h` and `stb_rect_pack.h`.

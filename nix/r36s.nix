# R36S / ArkOS (RK3326) cross builds against a published ArkOS sysroot.
#
# The sysroot tarball supplies aarch64 headers + shared libs (glibc ~2.30 era,
# GLES, OpenAL, …) so the binary can run on stock ArkOS — unlike pkgsCross
# alone, which links modern nixpkgs glibc/Mesa.
#
# ArkOS has no SDL3: SDL3 (KMS/DRM + GLES, device libraries loaded at
# runtime) and SDL3_image (stb backend) are cross-built here from nixpkgs'
# sources against the sysroot and shipped in the port's libs/, the same
# approach as sdl-jstest's nix/r36s.nix.
#
# Usage:
#   nix build .#arkos-sysroot
#   nix build .#pingus-r36s
#   nix build .#pingus-r36s-portmaster   # PortMaster tree for /roms/ports
#
{ lib
, stdenv
, stdenvNoCC
, sysrootSrc  # unpacked ArkOS sysroot tree (usr/, lib/): flake input github:grumnix/arkos-sysroot
, cmake
, pkg-config
, pkgsCross
, writeShellScript
, zip
, stb
, glm  # header-only; not present in ArkOS sysroot
, fetchurl
, dpkg
, sdl3        # only .src / .version are used
, sdl3-image  # only .src / .version are used
}:

let
  # Allow hash to be overridden by the user who already fetched the tarball;
  # if the placeholder remains, Nix will print the expected hash.
  khrplatformH = ../mk/r36s/include/KHR/khrplatform.h;

  arkosSysroot = stdenvNoCC.mkDerivation {
    pname = "arkos-sysroot";
    version = "0.1-openal";
    src = sysrootSrc;

    # Unpack-only: aarch64 ELF + linker scripts must not be touched by the
    # host fixup (patchelf "wrong ELF type", strip, shebang rewrite).
    dontConfigure = true;
    dontBuild = true;
    dontFixup = true;
    dontPatchELF = true;
    dontStrip = true;
    dontPatchShebangs = true;
    dontCheckForBrokenSymlinks = true;

    installPhase = ''
      runHook preInstall
      mkdir -p "$out"

      if [ -d usr ]; then
        cp -a . "$out/"
      elif [ -d sysroot/usr ]; then
        cp -a sysroot/. "$out/"
      else
        top=
        for d in *; do
          if [ -d "$d/usr" ]; then top="$d"; break; fi
        done
        if [ -z "$top" ]; then
          echo "arkos-sysroot: unrecognized tarball layout (no usr/):" >&2
          find . -maxdepth 3 -type d >&2 || true
          exit 1
        fi
        cp -a "$top"/. "$out/"
      fi

      test -d "$out/usr" || {
        echo "arkos-sysroot: missing $out/usr after install" >&2
        exit 1
      }

      for base in "$out/usr/include" "$out/usr/lib" "$out/lib"; do
        if [ -d "$base/aarch64-linux-gnu" ] && [ ! -e "$base/aarch64-unknown-linux-gnu" ]; then
          ln -sfn aarch64-linux-gnu "$base/aarch64-unknown-linux-gnu"
        fi
      done

      mkdir -p "$out/usr/include/KHR"
      cp -f ${khrplatformH} "$out/usr/include/KHR/khrplatform.h"

      # Debian libc.so linker scripts embed absolute /lib/... paths. Rewrite
      # ONLY the multiarch absolute prefixes (not a bare "/lib/" which would
      # re-match inside /nix/store/.../lib/... and double the path).
      find "$out" -type f \( -name 'libc.so' -o -name 'libpthread.so' -o -name 'libm.so' -o -name 'libdl.so' -o -name 'librt.so' -o -name 'libutil.so' -o -name 'libresolv.so' -o -name 'libanl.so' -o -name 'libBrokenLocale.so' -o -name 'libthread_db.so' \) 2>/dev/null | while read -r f; do
        if grep -qE 'GROUP|INPUT' "$f" 2>/dev/null; then
          echo "patching linker script $f"
          # Match only when the path starts at a token boundary (space, (, =).
          sed -i -E \
            -e "s#(^|[[:space:](=])/usr/lib/aarch64-linux-gnu/#\1$out/usr/lib/aarch64-linux-gnu/#g" \
            -e "s#(^|[[:space:](=])/lib/aarch64-linux-gnu/#\1$out/lib/aarch64-linux-gnu/#g" \
            "$f" || true
        fi
      done

      ln -sfn . "$out/sysroot"
      echo "arkos-sysroot ready" > "$out/SYSROOT.txt"
      runHook postInstall
    '';

    meta = with lib; {
      description = "ArkOS / R36S aarch64 sysroot (glibc + GLES + OpenAL)";
      license = licenses.free;
      platforms = platforms.linux;
      hydraPlatforms = [];
    };
  };

  crossPkgs = pkgsCross.aarch64-multiplatform;
  crossCc = crossPkgs.stdenv.cc;
  targetPrefix = crossCc.targetPrefix;

  # Wrappers inject -nostdinc + ordered isystem so:
  #   1) libstdc++ *headers* from nixpkgs gcc (compile only)
  #   2) gcc fixed headers (stddef.h)
  #   3) ArkOS glibc headers only (never gcc's modern sys-include)
  # That avoids __attr_dealloc_free errors from mixing glibc 2.30 cdefs with
  # modern stdlib.h, and keeps #include_next <stdlib.h> working.
  #
  # Link is different: GCC 15's libstdc++/libgcc_s need GLIBC_2.32–2.38, but
  # ArkOS is ~2.30. g++ also injects an absolute path to its own libstdc++.so,
  # so -L order alone is ignored. We therefore:
  #   - compile with modern headers + _GLIBCXX_USE_CXX11_ABI=0 (old ABI)
  #   - -nostdlib++ so g++ does not force its libstdc++; link sysroot -lstdc++
  #   - -static-libgcc (libgcc.a / libgcc_eh.a have no versioned GLIBC_2.3x deps)
  #   - -fexceptions: Pingus/tinygettext/prio use try/catch (unlike SuperTux M1)
  #   - --allow-shlib-undefined for DT_NEEDED of sysroot libs that exist on
  #     the device at runtime
  mkWrappers = sysroot: let
    gcc = crossCc.cc;
    tp = lib.removeSuffix "-" targetPrefix; # aarch64-unknown-linux-gnu
    libdir = "${sysroot}/usr/lib/aarch64-linux-gnu";
    cxxInc = "${gcc}/include/c++/${gcc.version}";
    cxxIncTarget = "${cxxInc}/${tp}";
    fixedInc = "${gcc}/lib/gcc/${tp}/${gcc.version}/include";
    fixedInc2 = "${gcc}/lib/gcc/${tp}/${gcc.version}/include-fixed";
    libgccDir = "${gcc}/lib/gcc/${tp}/${gcc.version}";
    gccLibOut = lib.getLib gcc;
    libgccLib = "${gccLibOut}/lib";
    libgccLibTarget = "${gccLibOut}/${tp}/lib";
    # Compile-only flags (safe with -c). No -L/-B lib paths that pull Scrt1.o.
    # -fexceptions: tinygettext / prio / Pingus use C++ exceptions; pair with
    # -static-libgcc so libgcc_eh is not the shared GCC 15 copy (GLIBC_2.35).
    commonCompile = ''
      -nostdinc \
      --sysroot=${sysroot} \
      -isystem ${fixedInc} \
      -isystem ${fixedInc2} \
      -isystem ${sysroot}/usr/include/aarch64-linux-gnu \
      -isystem ${sysroot}/usr/include \
      -pthread \
      -fexceptions \
      -march=armv8-a \
      -mtune=cortex-a35 \
    '';
    commonCompileCxx = ''
      -nostdinc \
      -D_GLIBCXX_USE_CXX11_ABI=0 \
      --sysroot=${sysroot} \
      -isystem ${cxxInc} \
      -isystem ${cxxIncTarget} \
      -isystem ${cxxInc}/backward \
      -isystem ${fixedInc} \
      -isystem ${fixedInc2} \
      -isystem ${sysroot}/usr/include/aarch64-linux-gnu \
      -isystem ${sysroot}/usr/include \
      -pthread \
      -fexceptions \
      -march=armv8-a \
      -mtune=cortex-a35 \
    '';
    # Link flags: sysroot first for libc; add modern gcc -L so
    # -static-libgcc can find libgcc.a / libgcc_eh.a (stdc++ is still the
    # absolute sysroot path in the cxx wrapper — not -lstdc++).
    # Explicit dynamic linker so the binary runs on ArkOS (not /nix/store/.../ld).
    commonLink = ''
      --sysroot=${sysroot} \
      -Wl,--sysroot=${sysroot} \
      -Wl,--dynamic-linker=/lib/ld-linux-aarch64.so.1 \
      -B${libdir} \
      -B${libgccDir} \
      -L${libdir} \
      -L${sysroot}/usr/lib \
      -L${sysroot}/lib \
      -L${sysroot}/lib/aarch64-linux-gnu \
      -L${libgccDir} \
      -L${libgccLib} \
      -L${libgccLibTarget} \
      -static-libgcc \
      -Wl,-Bdynamic \
      -l:libpthread.so.0 \
      -lm \
      -Wl,-rpath-link,${libdir} \
      -Wl,-rpath-link,${sysroot}/usr/lib/aarch64-linux-gnu \
      -Wl,-rpath-link,${sysroot}/lib/aarch64-linux-gnu \
      -Wl,-rpath-link,${sysroot}/usr/lib/aarch64-linux-gnu/pulseaudio \
      -Wl,-rpath-link,${sysroot}/lib/aarch64-linux-gnu/pulseaudio \
      -Wl,--allow-shlib-undefined \
      -Wl,--as-needed \
      -march=armv8-a \
      -mtune=cortex-a35 \
    '';
  in {
    cc = writeShellScript "aarch64-arkos-gcc" ''
      export PATH="${crossCc.bintools}/bin:$PATH"
      is_compile=
      for a in "$@"; do
        case "$a" in
          -c|-S|-E|-M|-MM|-MD|-MMD) is_compile=1 ;;
        esac
      done
      if [ -n "$is_compile" ]; then
        exec ${gcc}/bin/${targetPrefix}gcc \
          -B${crossCc.bintools}/bin \
          ${commonCompile} \
          "$@"
      else
        exec ${gcc}/bin/${targetPrefix}gcc \
          -B${crossCc.bintools}/bin \
          ${commonCompile} \
          ${commonLink} \
          "$@"
      fi
    '';
    # Link sysroot libstdc++ by absolute path so g++ cannot pick GCC 15's
    # (which requires GLIBCXX_3.4.32 not present on ArkOS).
    cxx = writeShellScript "aarch64-arkos-g++" ''
      export PATH="${crossCc.bintools}/bin:$PATH"
      is_compile=
      for a in "$@"; do
        case "$a" in
          -c|-S|-E|-M|-MM|-MD|-MMD) is_compile=1 ;;
        esac
      done
      if [ -n "$is_compile" ]; then
        exec ${gcc}/bin/${targetPrefix}g++ \
          -B${crossCc.bintools}/bin \
          ${commonCompileCxx} \
          "$@"
      else
        stdcpp=
        for cand in \
          "${libdir}/libstdc++.so" \
          "${libdir}/libstdc++.so.6" \
          "${sysroot}/usr/lib/libstdc++.so" \
          "${sysroot}/usr/lib/libstdc++.so.6" \
          "${sysroot}/lib/aarch64-linux-gnu/libstdc++.so" \
          "${sysroot}/lib/aarch64-linux-gnu/libstdc++.so.6"
        do
          if [ -e "$cand" ]; then stdcpp="$cand"; break; fi
        done
        if [ -z "$stdcpp" ]; then
          echo "aarch64-arkos-g++: no libstdc++ in sysroot" >&2
          exit 1
        fi
        extra_audio=
        for cand in \
          "${libdir}/libopenal.so" \
          "${libdir}/libopenal.so.1" \
          "${sysroot}/usr/lib/libopenal.so" \
          "${sysroot}/usr/lib/libopenal.so.1" \
          "${sysroot}/usr/lib/aarch64-linux-gnu/libopenal.so" \
          "${sysroot}/usr/lib/aarch64-linux-gnu/libopenal.so.1"
        do
          if [ -e "$cand" ]; then extra_audio="$extra_audio $cand"; break; fi
        done
        for cand in \
          "${libdir}/libmodplug.so" \
          "${libdir}/libmodplug.so.1" \
          "${sysroot}/usr/lib/libmodplug.so" \
          "${sysroot}/usr/lib/libmodplug.so.1" \
          "${sysroot}/usr/lib/aarch64-linux-gnu/libmodplug.so" \
          "${sysroot}/usr/lib/aarch64-linux-gnu/libmodplug.so.1"
        do
          if [ -e "$cand" ]; then extra_audio="$extra_audio $cand"; break; fi
        done
        exec ${gcc}/bin/${targetPrefix}g++ \
          -B${crossCc.bintools}/bin \
          ${commonCompileCxx} \
          -nostdlib++ \
          ${commonLink} \
          "$@" \
          -Wl,--no-as-needed "$stdcpp" $extra_audio \
          -Wl,-Bdynamic -l:libpthread.so.0 -lm \
          -Wl,--as-needed
      fi
    '';
  };

  # The ArkOS sysroot has libdrm/gbm libraries and headers but no
  # pkg-config files, which SDL3's KMS/DRM check requires, and no udev.
  # Ubuntu eoan's (ArkOS' base) dev packages fill that in; this sysroot is
  # only used to build SDL3, Pingus links against arkosSysroot.
  eoanDebs = [
    { file = "pool/main/libd/libdrm/libdrm2_2.4.99-1ubuntu1_arm64.deb"; sha256 = "570407f42d8fac13c20be388fa45a1739ae0e900b30d9a924bd6599cd5e64d45"; }
    { file = "pool/main/libd/libdrm/libdrm-dev_2.4.99-1ubuntu1_arm64.deb"; sha256 = "69071f9360391bdf3ec9a3842aef851b05aac363e9c35b89a8c31f8227d31af5"; }
    { file = "pool/main/m/mesa/libgbm1_19.2.1-1ubuntu1_arm64.deb"; sha256 = "c982ba0bc2e00522e82bdde0b510fee50185b89670ff77853074d7b591c1f054"; }
    { file = "pool/main/m/mesa/libgbm-dev_19.2.1-1ubuntu1_arm64.deb"; sha256 = "7732f9ebe793b7ea5dd45b7c7c531446ea6d9a4f366229630e70a1bd9a58252a"; }
    { file = "pool/main/s/systemd/libudev1_242-7ubuntu3_arm64.deb"; sha256 = "af9cb069b6900a330d6ccf82f9e346ab1d74d5d8df76f4a50b76f63602904610"; }
    { file = "pool/main/s/systemd/libudev-dev_242-7ubuntu3_arm64.deb"; sha256 = "2785dd52d59b7a590f5471b474fd8f09fd2ef5c79d889510b740e5ce95fc69fa"; }
  ];
  fetchDeb = d: fetchurl {
    url = "http://old-releases.ubuntu.com/ubuntu/${d.file}";
    inherit (d) sha256;
  };

  sdlSysroot = stdenvNoCC.mkDerivation {
    pname = "arkos-sysroot-sdl3";
    version = "0.1-openal+eoan-kmsdrm";
    dontUnpack = true;
    nativeBuildInputs = [ dpkg ];
    installPhase = ''
      mkdir -p $out
      cp -a ${arkosSysroot}/. $out/
      chmod -R u+w $out
      ${lib.concatMapStrings (d: "dpkg-deb -x ${fetchDeb d} $out\n") eoanDebs}
      # Re-root absolute symlinks (e.g. libudev.so -> /lib/...).
      find $out -type l | while read -r link; do
        target=$(readlink "$link")
        case "$target" in
          /nix/store/*) ;;
          /*) ln -sfn "$out$target" "$link" ;;
        esac
      done
    '';
    dontFixup = true;
  };

  # CMake cross flags shared by SDL3 and SDL3_image (C only).
  mkSdlCrossFlags = sysroot: wrappers: [
    "-DCMAKE_SYSTEM_NAME=Linux"
    "-DCMAKE_SYSTEM_PROCESSOR=aarch64"
    "-DCMAKE_SYSROOT=${sysroot}"
    "-DCMAKE_C_COMPILER=${wrappers.cc}"
    "-DCMAKE_AR=${crossCc.bintools.bintools}/bin/${targetPrefix}ar"
    "-DCMAKE_RANLIB=${crossCc.bintools.bintools}/bin/${targetPrefix}ranlib"
    "-DCMAKE_STRIP=${crossCc.bintools.bintools}/bin/${targetPrefix}strip"
    "-DCMAKE_BUILD_TYPE=Release"
    "-DCMAKE_SKIP_RPATH=ON"
  ];
  mkSdlCrossAttrs = sysroot: {
    nativeBuildInputs = [ cmake pkg-config ];
    strictDeps = true;
    PKG_CONFIG_PATH = "";
    PKG_CONFIG_LIBDIR = "${sysroot}/usr/lib/aarch64-linux-gnu/pkgconfig:${sysroot}/lib/aarch64-linux-gnu/pkgconfig:${sysroot}/usr/share/pkgconfig";
    PKG_CONFIG_SYSROOT_DIR = "${sysroot}";
    # aarch64 ELF built against the ArkOS glibc: keep host fixups away.
    dontPatchELF = true;
    dontPatchShebangs = true;
    dontStrip = true;
    preConfigure = ''
      export NIX_DONT_SET_RPATH=1
      export NIX_NO_SELF_RPATH=1
    '';
  };

  # SDL3 for KMS/DRM + GLES; libdrm / gbm / EGL / udev are loaded at
  # runtime from the device.
  sdl3R36s = stdenv.mkDerivation (mkSdlCrossAttrs sdlSysroot // {
    pname = "sdl3-r36s";
    inherit (sdl3) version src;
    cmakeFlags = mkSdlCrossFlags sdlSysroot (mkWrappers sdlSysroot) ++ [
      "-DSDL_SHARED=ON"
      "-DSDL_STATIC=OFF"
      "-DSDL_TESTS=OFF"
      "-DSDL_TEST_LIBRARY=OFF"
      "-DSDL_EXAMPLES=OFF"
      "-DSDL_REVISION=SDL-${sdl3.version}"
      "-DSDL_VENDOR_INFO=Pingus R36S"
      "-DSDL_UNIX_CONSOLE_BUILD=ON"
      "-DSDL_KMSDRM=ON"
      "-DSDL_OPENGLES=ON"
      "-DSDL_OPENGL=OFF"
      "-DSDL_VULKAN=OFF"
      "-DSDL_RENDER_VULKAN=OFF"
      "-DSDL_RENDER_GPU=OFF"
      "-DSDL_GPU=OFF"
      "-DSDL_X11=OFF"
      "-DSDL_WAYLAND=OFF"
      # Pingus plays sound through OpenAL, not SDL audio.
      "-DSDL_ALSA=OFF"
      "-DSDL_PULSEAUDIO=OFF"
      "-DSDL_PIPEWIRE=OFF"
      "-DSDL_JACK=OFF"
      "-DSDL_SNDIO=OFF"
      "-DSDL_DBUS=OFF"
      "-DSDL_IBUS=OFF"
      "-DSDL_LIBURING=OFF"
      "-DSDL_HIDAPI_LIBUSB=OFF"
      "-DSDL_LIBUDEV=ON"
      # eoan has libudev.so under /lib (rerooted into the sysroot).
      "-DCMAKE_LIBRARY_PATH=/lib/aarch64-linux-gnu"
    ];
  });

  # SDL3_image with the built-in stb (PNG/JPEG loading) and miniz
  # (IMG_SavePNG) code: no image libraries needed on the device.
  sdl3ImageR36s = stdenv.mkDerivation (mkSdlCrossAttrs arkosSysroot // {
    pname = "sdl3-image-r36s";
    inherit (sdl3-image) version src;
    cmakeFlags = mkSdlCrossFlags arkosSysroot (mkWrappers arkosSysroot) ++ [
      "-DSDL3_DIR=${sdl3R36s}/lib/cmake/SDL3"
      "-DCMAKE_FIND_ROOT_PATH=${sdl3R36s}"
      "-DBUILD_SHARED_LIBS=ON"
      "-DSDLIMAGE_SAMPLES=OFF"
      "-DSDLIMAGE_TESTS=OFF"
      "-DSDLIMAGE_VENDORED=OFF"
      "-DSDLIMAGE_DEPS_SHARED=OFF"
      "-DSDLIMAGE_BACKEND_STB=ON"
      "-DSDLIMAGE_PNG_LIBPNG=OFF"
      "-DSDLIMAGE_AVIF=OFF"
      "-DSDLIMAGE_JXL=OFF"
      "-DSDLIMAGE_TIF=OFF"
      "-DSDLIMAGE_WEBP=OFF"
    ];
  });

  mkPingusR36s = {
    src
  , version
  , pname ? "pingus-r36s"
  # Requires libopenal (+ optional libmodplug) in the published ArkOS sysroot.
  # PortMaster ships copies under pingus/libs/ so stock images without apt work.
  , enableSound ? true
  }:
    let
      wrappers = mkWrappers arkosSysroot;
    in
    stdenv.mkDerivation {
      inherit pname version src;

      nativeBuildInputs = [
        cmake
        pkg-config
        crossCc.bintools
      ];

      strictDeps = true;

      # Avoid host cmakeDefaults forcing the wrong compilers after our flags.
      cmakeFlags = [
        "-DCMAKE_SYSTEM_NAME=Linux"
        "-DCMAKE_SYSTEM_PROCESSOR=aarch64"
        "-DCMAKE_SYSROOT=${arkosSysroot}"
        "-DCMAKE_FIND_ROOT_PATH=${arkosSysroot};${sdl3R36s};${sdl3ImageR36s}"
        "-DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER"
        "-DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY"
        "-DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY"
        "-DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY"
        "-DCMAKE_C_COMPILER=${wrappers.cc}"
        "-DCMAKE_CXX_COMPILER=${wrappers.cxx}"
        "-DCMAKE_C_COMPILER_WORKS=1"
        "-DCMAKE_CXX_COMPILER_WORKS=1"
        "-DCMAKE_C_COMPILER_FORCED=TRUE"
        "-DCMAKE_CXX_COMPILER_FORCED=TRUE"
        # Device binary must use ArkOS libs at runtime, not nix store paths.
        # Skipping RPATH rewrite also avoids cmake_install.cmake failing when
        # the linked RUNPATH does not contain the sysroot's /usr/lib/... path.
        "-DCMAKE_SKIP_RPATH=ON"
        "-DCMAKE_SKIP_INSTALL_RPATH=ON"
        "-DCMAKE_BUILD_WITH_INSTALL_RPATH=OFF"
        "-DCMAKE_INSTALL_RPATH="
        "-DCMAKE_BUILD_TYPE=Release"
        "-DSDL3_DIR=${sdl3R36s}/lib/cmake/SDL3"
        "-DSDL3_image_DIR=${sdl3ImageR36s}/lib/cmake/SDL3_image"
        "-DBUILD_TESTS=OFF"
        "-DBUILD_EXTRA=OFF"
        "-DWARNINGS=OFF"
        "-DWERROR=OFF"
        # R36S is GLES2-only (Mali/Panfrost); desktop OpenGL is not in the sysroot.
        "-DPINGUS_USE_GLES=ON"
        # ArkOS sysroot has no glm cmake config.
        "-DSTB_INCLUDE_DIR=${stb}/include/stb"
        "-DPINGUS_GLM_INCLUDE_DIR=${glm}/include"
        # Forced cross-compiler cannot try_compile pthread; ArkOS glibc has it.
        "-DCMAKE_HAVE_LIBC_PTHREAD=1"
        "-DCMAKE_THREAD_LIBS_INIT=-pthread"
        "-DPTHREAD_LIBRARY=pthread"
        "-DPINGUS_ENABLE_SOUND=${if enableSound then "ON" else "OFF"}"
        # Slim codec set (same as Android/wasm): WAV + modplug modules only.
        "-DWSTSOUND_WITH_MPG123=OFF"
        "-DWSTSOUND_WITH_VORBIS=OFF"
        "-DWSTSOUND_WITH_OPUS=OFF"
        "-DWSTSOUND_WITH_MODPLUG=${if enableSound then "ON" else "OFF"}"
        "-DWSTSOUND_WITH_EFX=OFF"
        # No xdgcpp / jsoncpp in the published ArkOS sysroot (desktop helpers).
        "-DPINGUS_NO_XDGCPP=ON"
        # GCC 15 headers vs ArkOS libstdc++: shim missing ABI symbols.
        "-DPINGUS_CXXABI_SHIM=${../mk/r36s/cxxabi_shim.cpp}"
        # Relative data next to the binary on device (PortMaster layout).
        "-DPROJECT_VERSION_FULL=${version}"
      ];

      # Do not let nix stdenv rewrite RUNPATH to modern glibc / gcc-15 libs,
      # or shebangs on helper scripts to /nix/store/.../bash.
      dontPatchELF = true;
      dontStrip = true;
      dontPatchShebangs = true;

      preConfigure = ''
        # Prevent stdenv from injecting -rpath to modern nixpkgs glibc/gcc.
        export NIX_DONT_SET_RPATH=1
        export NIX_NO_SELF_RPATH=1

        export PKG_CONFIG="pkg-config"
        export PKG_CONFIG_SYSROOT_DIR="${arkosSysroot}"
        export PKG_CONFIG_DIR=""
        export PKG_CONFIG_PATH=""
        export PKG_CONFIG_LIBDIR="${arkosSysroot}/usr/lib/aarch64-linux-gnu/pkgconfig:${arkosSysroot}/usr/lib/pkgconfig:${arkosSysroot}/usr/share/pkgconfig"

        ZLIB_LIB=
        for cand in \
          "${arkosSysroot}/usr/lib/aarch64-linux-gnu/libz.so" \
          "${arkosSysroot}/lib/aarch64-linux-gnu/libz.so" \
          "${arkosSysroot}/usr/lib/aarch64-linux-gnu/libz.so.1" \
          "${arkosSysroot}/lib/aarch64-linux-gnu/libz.so.1"
        do
          if [ -e "$cand" ]; then ZLIB_LIB="$cand"; break; fi
        done
        if [ -z "$ZLIB_LIB" ]; then
          echo "arkos-sysroot: no libz.so found" >&2
          exit 1
        fi
        cmakeFlagsArray+=(
          "-DZLIB_INCLUDE_DIR=${arkosSysroot}/usr/include"
          "-DZLIB_LIBRARY=$ZLIB_LIB"
        )

        # Explicit GLES/EGL from ArkOS sysroot (find_library can miss under ONLY mode).
        GLESV2_LIB=
        EGL_LIB=
        for cand in           "${arkosSysroot}/usr/lib/aarch64-linux-gnu/libGLESv2.so"           "${arkosSysroot}/lib/aarch64-linux-gnu/libGLESv2.so"           "${arkosSysroot}/usr/lib/libGLESv2.so"
        do
          if [ -e "$cand" ]; then GLESV2_LIB="$cand"; break; fi
        done
        for cand in           "${arkosSysroot}/usr/lib/aarch64-linux-gnu/libEGL.so"           "${arkosSysroot}/lib/aarch64-linux-gnu/libEGL.so"           "${arkosSysroot}/usr/lib/libEGL.so"
        do
          if [ -e "$cand" ]; then EGL_LIB="$cand"; break; fi
        done
        if [ -z "$GLESV2_LIB" ]; then
          echo "arkos-sysroot: no libGLESv2.so found" >&2
          find "${arkosSysroot}" -name 'libGLESv2*' 2>/dev/null | head -20 >&2 || true
          exit 1
        fi
        cmakeFlagsArray+=(
          "-DPINGUS_GLESV2_LIB=$GLESV2_LIB"
        )
        if [ -n "$EGL_LIB" ]; then
          cmakeFlagsArray+=(
            "-DPINGUS_EGL_LIB=$EGL_LIB"
          )
        fi

        if [ "${if enableSound then "1" else "0"}" = "1" ]; then
          OPENAL_LIB=
          OPENAL_INC=
          for cand in \
            "${arkosSysroot}/usr/lib/aarch64-linux-gnu/libopenal.so" \
            "${arkosSysroot}/usr/lib/libopenal.so" \
            "${arkosSysroot}/lib/aarch64-linux-gnu/libopenal.so" \
            "${arkosSysroot}/usr/lib/aarch64-linux-gnu/libopenal.so.1" \
            "${arkosSysroot}/usr/lib/libopenal.so.1"
          do
            if [ -e "$cand" ]; then OPENAL_LIB="$cand"; break; fi
          done
          # Non-Emscripten wstsound includes <al.h>/<alext.h> (not <AL/al.h>),
          # so OPENAL_INCLUDE_DIR must be the AL/ directory itself.
          for cand in \
            "${arkosSysroot}/usr/include/AL" \
            "${arkosSysroot}/usr/include/aarch64-linux-gnu/AL"
          do
            if [ -f "$cand/al.h" ]; then OPENAL_INC="$cand"; break; fi
          done
          if [ -z "$OPENAL_LIB" ] || [ -z "$OPENAL_INC" ]; then
            echo "arkos-sysroot: OpenAL required for enableSound but not found" >&2
            find "${arkosSysroot}" -name 'libopenal*' -o -name 'al.h' 2>/dev/null | head -30 >&2 || true
            exit 1
          fi
          cmakeFlagsArray+=(
            "-DOPENAL_LIBRARY=$OPENAL_LIB"
            "-DOPENAL_INCLUDE_DIR=$OPENAL_INC"
          )

          MODPLUG_LIB=
          MODPLUG_INC=
          for cand in \
            "${arkosSysroot}/usr/lib/aarch64-linux-gnu/libmodplug.so" \
            "${arkosSysroot}/usr/lib/libmodplug.so" \
            "${arkosSysroot}/lib/aarch64-linux-gnu/libmodplug.so" \
            "${arkosSysroot}/usr/lib/aarch64-linux-gnu/libmodplug.so.1" \
            "${arkosSysroot}/usr/lib/libmodplug.so.1"
          do
            if [ -e "$cand" ]; then MODPLUG_LIB="$cand"; break; fi
          done
          for cand in \
            "${arkosSysroot}/usr/include" \
            "${arkosSysroot}/usr/include/aarch64-linux-gnu"
          do
            if [ -f "$cand/libmodplug/modplug.h" ] || [ -f "$cand/modplug.h" ]; then
              MODPLUG_INC="$cand"; break
            fi
          done
          if [ -z "$MODPLUG_LIB" ] || [ -z "$MODPLUG_INC" ]; then
            echo "arkos-sysroot: libmodplug required for enableSound but not found" >&2
            find "${arkosSysroot}" -name 'libmodplug*' -o -name 'modplug.h' 2>/dev/null | head -30 >&2 || true
            exit 1
          fi
          cmakeFlagsArray+=(
            "-DMODPLUG_LIBRARY=$MODPLUG_LIB"
            "-DMODPLUG_INCLUDE_DIRECTORY=$MODPLUG_INC"
          )
        fi
      '';

      postInstall = ''
        mkdir -p $out/share/pingus $out/lib/pingus
        # CMake may have installed data/ as non-writable; ensure we can add files.
        chmod -R u+w $out/share/pingus || true
        if [ -d "$src/data" ]; then
          cp -a "$src/data/." $out/share/pingus/ || true
          chmod -R u+w $out/share/pingus || true
        fi

        # SDL3 + SDL3_image are not part of ArkOS: always ship them.
        for f in ${sdl3R36s}/lib/libSDL3.so.0 ${sdl3ImageR36s}/lib/libSDL3_image.so.0; do
          cp -L "$f" "$out/lib/pingus/"
        done
        chmod u+w $out/lib/pingus/libSDL3*.so.0
        ${crossCc.bintools.bintools}/bin/${targetPrefix}strip $out/lib/pingus/libSDL3*.so.0

        # Ship OpenAL Soft + libmodplug next to the port so stock ArkOS
        # (without apt install) can load them via LD_LIBRARY_PATH.
        if [ "${if enableSound then "1" else "0"}" = "1" ]; then
          # Quoted: stdenv enables nullglob, so a bare libopenal.so* would
          # expand to nothing here and silently skip the copy.
          for pattern in 'libopenal.so*' 'libmodplug.so*'; do
            found=
            for dir in \
              "${arkosSysroot}/usr/lib/aarch64-linux-gnu" \
              "${arkosSysroot}/usr/lib" \
              "${arkosSysroot}/lib/aarch64-linux-gnu" \
              "${arkosSysroot}/lib"
            do
              for f in "$dir"/$pattern; do
                if [ -e "$f" ]; then
                  cp -a "$f" "$out/lib/pingus/"
                  found=1
                fi
              done
              # The sysroot has the same files under usr/lib and lib.
              if [ -n "$found" ]; then break; fi
            done
            if [ -z "$found" ]; then
              echo "postInstall: missing $pattern in sysroot" >&2
              exit 1
            fi
          done
          # Prefer real .so files over broken relative symlinks in the copy.
          chmod -R u+w "$out/lib/pingus" || true
          ls -la "$out/lib/pingus" || true
        fi
        cat > $out/share/pingus/README-R36S.txt << EOF_README
Pingus — R36S / ArkOS (sysroot-linked)
====================================================

Binary: bin/pingus
  Linked against the ArkOS aarch64 sysroot (GLES) and the bundled SDL3 +
  SDL3_image in lib/pingus/ (put that directory on LD_LIBRARY_PATH).

Deploy the binary + share/pingus data to the device.

Controls (important)
--------------------
Pingus uses the SDL Joystick API (raw indices). PortMaster still exports
SDL_GAMECONTROLLERCONFIG for other ports and for a future GameController path.

  Preferred: nix build .#pingus-r36s-portmaster
  and install under /roms/ports/ (launcher sources PortMaster control.txt).

  Manual SSH runs need no mapping for basic joystick input. See
  mk/r36s/CROSSCOMPILE.md for GLES env tips and exit-hotkey helpers..
EOF_README
        cat > $out/share/pingus/pingus.sh << 'LAUNCH'
#!/bin/bash
DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$DIR"
BIN="$DIR/../bin/pingus"
if [ ! -x "$BIN" ]; then BIN="$DIR/pingus"; fi
# Without PortMaster control.txt, set SDL_GAMECONTROLLERCONFIG for GO-Super
# or the pad stays joystick-only (see mk/r36s/CROSSCOMPILE.md).
if [ -d "$DIR/libs" ]; then
  export LD_LIBRARY_PATH="$DIR/libs''${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
elif [ -d "$DIR/../lib/pingus" ]; then
  export LD_LIBRARY_PATH="$DIR/../lib/pingus''${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi
exec "$BIN" --software-cursor --controller "$DIR/data/controller/r36s.scm" --fullscreen "$@"
LAUNCH
        chmod +x $out/share/pingus/pingus.sh
      '';

      meta = with lib; {
        description = "Pingus for R36S/ArkOS (sysroot-linked aarch64)";
        license = licenses.gpl3Plus;
        platforms = platforms.linux;
        hydraPlatforms = [];
      };
    };

  # Wrap a mkPingusR36s result as a PortMaster-ready tree:
  #   Pingus.sh + pingus/ + metadata
  # Copy into /roms/ports/ or zip for PortMaster autoinstall.
  mkPingusR36sPortMaster = {
    r36sPkg
  , version
  , pname ? "pingus-r36s-portmaster"
  , title ? "Pingus"
  , scriptName ? "Pingus.sh"
  , portDirName ? "pingus"
  , screenshotSrc ? ../data/icons/hicolor/128x128/apps/pingus.png
  }:
    stdenvNoCC.mkDerivation {
      inherit pname version;
      dontUnpack = true;
      dontConfigure = true;
      dontBuild = true;
      # Device must run the launcher with ArkOS /bin/bash — never rewrite
      # shebangs to a nix store path (causes "bad interpreter" on R36S).
      dontPatchShebangs = true;
      dontFixup = true;

      # Binary is already cross-built; this is only packaging.
      nativeBuildInputs = [ ];

      installPhase = ''
        set -euo pipefail
        root="$out"
        gamedir="$root/${portDirName}"
        mkdir -p "$gamedir/data" "$gamedir/licenses" "$gamedir/conf"

        # Real ELF in bin/ (PINGUS_DEFAULT_DATADIR is baked in; PortMaster passes --datadir).
        if [ -x "${r36sPkg}/bin/pingus" ]; then
          install -m755 "${r36sPkg}/bin/pingus" "$gamedir/pingus"
        else
          echo "portmaster: no pingus binary under ${r36sPkg}/bin" >&2
          ls -la "${r36sPkg}/bin" 2>/dev/null || true
          head -3 "${r36sPkg}/bin/pingus" 2>/dev/null || true
          exit 1
        fi

        # Bundled OpenAL / modplug (from r36s package, originally sysroot).
        if [ -d "${r36sPkg}/lib/pingus" ]; then
          mkdir -p "$gamedir/libs"
          cp -a "${r36sPkg}/lib/pingus/." "$gamedir/libs/"
          chmod -R u+w "$gamedir/libs" || true
        fi

        # Game data (CMake DATA_PREFIX was share/pingus).
        # Store paths are mode 444/555; make writable so we can drop helpers.
        if [ -d "${r36sPkg}/share/pingus" ]; then
          cp -a "${r36sPkg}/share/pingus/." "$gamedir/data/"
          chmod -R u+w "$gamedir/data"
          # Keep only game assets under data/; drop packaging helpers
          rm -f "$gamedir/data/pingus.sh" \
                "$gamedir/data/README-R36S.txt"
        fi

        # Placeholder / project icon as screenshot + cover (PortMaster wants
        # 4:3 gameplay ideally; icon is fine until a real capture is added).
        if [ -f "${screenshotSrc}" ]; then
          cp -f "${screenshotSrc}" "$root/screenshot.png"
          cp -f "${screenshotSrc}" "$root/cover.png"
          cp -f "${screenshotSrc}" "$gamedir/cover.png"
        else
          # Minimal valid 1x1 PNG if the asset is missing
          printf '\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR\x00\x00\x00\x01\x00\x00\x00\x01\x08\x02\x00\x00\x00\x90wS\xde\x00\x00\x00\x0cIDATx\x9cc\xf8\x0f\x00\x00\x01\x01\x00\x05\x18\xd8N\x00\x00\x00\x00IEND\xaeB`\x82' \
            > "$root/screenshot.png"
          cp -f "$root/screenshot.png" "$root/cover.png"
          cp -f "$root/screenshot.png" "$gamedir/cover.png"
        fi

        # License stubs
        if [ -d "${r36sPkg}/share/licenses" ]; then
          cp -a "${r36sPkg}/share/licenses/." "$gamedir/licenses/" || true
        fi
        cat > "$gamedir/licenses/README.txt" << 'EOF_LIC'
Pingus — see upstream GPL-3.0-or-later and LICENSES/ in the source tree.
This PortMaster package redistributes the game binary and data for ArkOS/R36S.
EOF_LIC

        # PortMaster launch script (sources control.txt → SDL_GAMECONTROLLERCONFIG)
        cat > "$root/${scriptName}" << 'EOF_LAUNCH'
#!/bin/bash
# Pingus — PortMaster launcher for R36S / ArkOS

XDG_DATA_HOME=''${XDG_DATA_HOME:-$HOME/.local/share}

if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi

source "$controlfolder/control.txt"
[ -f "''${controlfolder}/mod_''${CFW_NAME}.txt" ] && source "''${controlfolder}/mod_''${CFW_NAME}.txt"
get_controls

GAMEDIR="/$directory/ports/pingus"
CONFDIR="$GAMEDIR/conf"

mkdir -p "$CONFDIR"
# SD/FAT copies can leave files non-writable for user "ark"
chmod -R u+rwX "$GAMEDIR" 2>/dev/null || true
cd "$GAMEDIR" || exit 1

if [ -w "$GAMEDIR" ]; then
  > "$GAMEDIR/log.txt" 2>/dev/null && exec > >(tee -a "$GAMEDIR/log.txt") 2>&1 || true
fi

export XDG_DATA_HOME="$CONFDIR"
export XDG_CONFIG_HOME="$CONFDIR"
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"
# Bundled SDL3 / SDL3_image (not on ArkOS); prefer bundled OpenAL Soft /
# libmodplug over any system copy.
if [ -d "$GAMEDIR/libs" ]; then
  export LD_LIBRARY_PATH="$GAMEDIR/libs''${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi

# Native aarch64 SDL3 joystick input; gptokeyb optional for exit hotkey.
pm_platform_helper "$GAMEDIR/pingus" 2>/dev/null || true

# Force on-device data + config dirs (do not use any baked-in install prefix).
# Prefer --renderer opengl (GLES) on R36S; --renderer sdl is a software fallback.
# Software cursor: no mouse; pad via SDL joystick.
./pingus \
  --datadir "$GAMEDIR/data" \
  --userdir "$CONFDIR" \
  --renderer sdl \
  --software-cursor \
  --controller "$GAMEDIR/data/controller/r36s.scm" \
  --fullscreen \
  "$@"
pm_finish 2>/dev/null || true
EOF_LAUNCH
        chmod +x "$root/${scriptName}"

        # port.json (PortMaster catalog / autoinstall metadata)
        cat > "$root/port.json" << EOF_JSON
{
  "version": 2,
  "name": "pingus.zip",
  "items": [
    "${scriptName}",
    "${portDirName}"
  ],
  "items_opt": null,
  "attr": {
    "title": "${title}",
    "desc": "Classic Pingus (SDL3 + GLES2) for ArkOS / R36S. Free jump-and-run platformer starring Tux.",
    "inst": "Ready to run. Copy Pingus.sh and the pingus/ folder into /roms/ports/ (or install the zip via PortMaster autoinstall).",
    "genres": ["platform", "action"],
    "porter": ["Pingus-Origins"],
    "image": {},
    "rtr": true,
    "runtime": null,
    "reqs": [],
    "arch": ["aarch64"]
  }
}
EOF_JSON

        # EmulationStation metadata (cover used as list art)
        cat > "$root/gameinfo.xml" << EOF_XML
<?xml version="1.0" encoding="utf-8"?>
<gameList>
  <game>
    <path>./${scriptName}</path>
    <name>${title}</name>
    <desc>Classic Pingus — free jump-and-run platformer starring Tux. SDL3 + GLES2 build for ArkOS / R36S.</desc>
    <releasedate>20040511T000000</releasedate>
    <developer>Pingus Team</developer>
    <publisher>Pingus-Origins</publisher>
    <genre>Platform</genre>
    <image>./${portDirName}/cover.png</image>
  </game>
</gameList>
EOF_XML

        cat > "$root/README.md" << 'EOF_README'
## Pingus (R36S / ArkOS)

Native **aarch64** build linked against the ArkOS sysroot (GLES2), with SDL3 + SDL3_image bundled in `libs/`.

### Install

1. Copy `Pingus.sh` and the `pingus/` directory to `/roms/ports/` on the device, **or**
2. Zip this folder and place the zip in `ports/PortMaster/autoinstall/`, then open PortMaster once.

### Controls (required)

Pingus reads the pad via the **SDL Joystick API** (raw button/axis indices).
`SDL_GAMECONTROLLERCONFIG` is still exported by this launcher for consistency
with other PortMaster ports; it does not remap Pingus’s joystick bindings.

**This PortMaster launcher** sources `control.txt` (`get_controls`). Prefer
launching via EmulationStation **Ports** (or the `.sh` script). Select+Start
exit is handled by gptokeyb/oga_controls when the launcher starts them — not
by Pingus itself.

In-game: D-pad / left stick move; face buttons follow the device’s joystick
indices (see `mk/r36s/CROSSCOMPILE.md`).

### Credits

Thanks to the Pingus developers and the PortMaster / ArkOS communities.
EOF_README

        '';

      meta = with lib; {
        description = "PortMaster package of Pingus for R36S/ArkOS";
        license = licenses.gpl3Plus;
        platforms = platforms.linux;
        hydraPlatforms = [];
      };
    };

  # Zip of the PortMaster tree for autoinstall (ports/PortMaster/autoinstall/).
  # Flat archive: launcher + port dir + metadata at zip root (matches port.json).
  mkPingusR36sPortMasterZip = {
    portMasterPkg
  , version
  , pname ? "pingus-r36s-portmaster-zip"
  , zipName ? "pingus.zip"
  }:
    stdenvNoCC.mkDerivation {
      inherit pname version;
      dontUnpack = true;
      dontConfigure = true;
      dontBuild = true;
      dontFixup = true;
      dontPatchShebangs = true;

      nativeBuildInputs = [ zip ];

      installPhase = ''
        set -euo pipefail
        mkdir -p "$out"
        ( cd "${portMasterPkg}" && zip -r -9 "$out/${zipName}" . )
      '';

      meta = with lib; {
        description = "PortMaster autoinstall zip of Pingus for R36S/ArkOS";
        license = licenses.gpl3Plus;
        platforms = platforms.linux;
        hydraPlatforms = [];
      };
    };

in
{
  inherit arkosSysroot sdlSysroot sdl3R36s sdl3ImageR36s mkPingusR36s mkPingusR36sPortMaster mkPingusR36sPortMasterZip;
}

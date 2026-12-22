{ self
, stdenv
, lib
, tinycmmc_lib

, stb
, sdl3
, sdl3-image
, cmake

, gtest

, makeWrapper
, libGL
, libGLU
, pkg-config
, mcfgthreads

, argpp
, geomcpp
, logmich
, priocpp
, strutcpp

, tinygettext
, uitest
, wstsound
, xdgcpp
, useGLES2 ? false
, communityPython ? null
, libglvnd ? null
, addDriverRunpath ? null
}:

let
  pingus_version = tinycmmc_lib.versionFromVERSION self;
in
stdenv.mkDerivation rec {
  pname = if useGLES2 then "pingus-gles2" else "pingus";
  version = pingus_version;

  src = lib.cleanSourceWith {
    src = ./.;
    filter = path: type:
      let base = baseNameOf path; in
      !(base == ".git" || base == "result" || base == "build"
        || lib.hasSuffix ".bundle" base);
  };

  enableParallelBuilding = true;

  cmakeFlags = [
    "-DWARNINGS=ON"
    "-DWERROR=ON"
    "-DBUILD_EXTRA=OFF"
    "-DBUILD_TESTS=OFF" # tests fail due to SDLmain vs GTest::Main
    "-DPROJECT_VERSION_FULL=${pingus_version}"
    "-DPINGUS_USE_GLES=${if useGLES2 then "ON" else "OFF"}"
  ] ++ lib.optionals (communityPython != null) [
    "-DWITH_COMMUNITY=ON"
    "-DPython3_EXECUTABLE=${communityPython}/bin/python3"
  ];

  nativeBuildInputs = [
    cmake
    pkg-config
  ] ++ (lib.optional (!stdenv.hostPlatform.isWindows) makeWrapper)
    ++ (lib.optional (useGLES2 && addDriverRunpath != null) addDriverRunpath);

  preConfigure = ''
    echo "$version" > VERSION
  '';

  postFixup = ''
  ''
  + (lib.optionalString (useGLES2 && !stdenv.hostPlatform.isWindows && addDriverRunpath != null) ''
     addDriverRunpath $out/bin/pingus
  '')
  + (lib.optionalString stdenv.hostPlatform.isWindows ''
     mkdir -p $out/bin/
     find ${mcfgthreads} -iname "*.dll" -exec ln -sfv {} $out/bin/ \;
     find ${stdenv.cc.cc} -iname "*.dll" -exec ln -sfv {} $out/bin/ \;
     ln -sfv ${sdl3}/bin/*.dll $out/bin/
     ln -sfv ${sdl3-image}/bin/*.dll $out/bin/
     ln -sfv ${wstsound}/bin/*.dll $out/bin/ || true
     ln -sfv ${tinygettext}/bin/*.dll $out/bin/ || true
     ln -sfv ${priocpp}/bin/*.dll $out/bin/ || true
   '');

  buildInputs = [
    stb
    sdl3
    sdl3-image

    argpp
    geomcpp
    logmich
    priocpp
    strutcpp
    tinygettext
    uitest
    wstsound
  ]
  ++ lib.optionals (!stdenv.hostPlatform.isWindows) [
    libGL
    libGLU
    gtest
    xdgcpp
  ]
  ++ lib.optional (useGLES2 && libglvnd != null) libglvnd;
}

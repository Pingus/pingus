# SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later

{ stdenvNoCC, communityPython, openssl, pingus, runtimeShell }:

stdenvNoCC.mkDerivation {
  pname = "pingus-community";
  inherit (pingus) version;
  src = ../tools/community;

  nativeCheckInputs = [ openssl ];
  doCheck = true;
  checkPhase = ''
    TEST_DATA=${pingus}/share/pingus ${communityPython}/bin/python3 -EsB test_community.py -v
  '';

  installPhase = ''
    mkdir -p "$out/bin" "$out/libexec"
    cp community.py identity.py level.py protocol.py relay.py ui.py "$out/libexec/"
    cat > "$out/bin/pingus-community" <<SCRIPT
    #!${runtimeShell}
    exec ${communityPython}/bin/python3 -EsB "$out/libexec/community.py" \
      --binary ${pingus}/bin/pingus --data ${pingus}/share/pingus "\$@"
    SCRIPT
    chmod +x "$out/bin/pingus-community"
  '';
  meta.mainProgram = "pingus-community";
}

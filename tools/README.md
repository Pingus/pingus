Window management smoke test
----------------------------

From the repository root, run `tools/test-window.sh /path/to/pingus opengl`
or substitute `sdl` to test the fallback. The test runs an isolated X11
desktop with software rendering. It needs Bash, Xvfb, xauth, dbus-run-session,
xfwm4, xterm, xdotool, wmctrl, xrandr and the usual GNU command-line tools.


pingus-cvs-build:
  Shell script that downloads and builds Pingus and all the dependencies
  automatically from CVS

clanlib/:
  A bunch small bugfix patches for ClanLib, which aren't in the
  official version.

extract-gettext.*:
  extracts english messages from xml files and puts them into a .po
  style file


Converting old .xml levels into .pingus format
----------------------------------------------

Converting is a multi stage process, first step is to update old v1 `.xml`
format to a newer v2 `.xml`:

    xsltproc tools/pingusv1tov2.xsl your_level_v1.xml > your_level_v2.xml

Next step is converting the `.xml` to the s-expression based `.pingus` format:

    ruby tools/xml2sexpr.rb your_level_v2.xml your_level_v2.pingus

Final step is updating old resource path names into new ones:

    sed -i -f tools/pingus-old-resource-convert.sed your_level_v2.pingus


# EOF #
Camera screenshot comparisons
-----------------------------

Run `tools/test-zoom.sh /path/to/pingus opengl` from the repository root.
Use the same command with a GLES2 build, or pass `sdl` for the fallback.
The script uses Xvfb, xauth, Bash, xdotool, ImageMagick 7 and GNU coreutils.
It compares the level and fixed controls before and after wheel zoom,
reset and fit in play and edit modes at 100% and 200% UI scale. Each run
uses an isolated profile and compares pixels within the same renderer.

Editor button checks
--------------------

Run `tools/test-editor-buttons.sh /path/to/pingus opengl` with the same
dependencies as the zoom test. It checks toolbar and category selection,
Help dismissal and dialog changes at 100% and 200% UI scale.

Offscreen layer test
--------------------

Configure with `BUILD_TESTS=ON` and build the `frame_layer_test` target.
From the repository root, run `xvfb-run -a /path/to/build/test/frame_layer_test opengl`
or pass `sdl`. The test renders an asymmetric frame offscreen, composites
it over a second frame and samples actual pixels. It checks orientation,
crossfade opacity and, on GL and GLES, the chalkboard wipe.

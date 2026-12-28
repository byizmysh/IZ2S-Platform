# Console menu sources

This local build directory is outside the desktop runtime inventory. Run
`python3 rebuild.py` here to rebuild the user-facing menu, settings tile,
launcher and SD archive. It requires the archived local compiler inputs
in `local-links.json`, the Switch homebrew SDK, shader tools and Python
with Pillow. The links exist only during compilation. The previous SD
package supplies the bundled applications.

Run `sh check-native.sh` for the preference, routing and UI tests,
`python3 -B check-card.py` for a disposable card and `node check-ui.cjs`
from this directory's parent panel root using the script's relative path
`node sources/console-menu/check-ui.cjs` for browser checks.

See [Launcher experiments](LAUNCHER-TESTING.md) for the incremental features, local update packages and tests.

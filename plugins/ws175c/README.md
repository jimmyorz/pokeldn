# WS175C Firmware

This plugin adds two firmware choices to **Board** in the pokeldn desktop app (Plugin API 1.15 or later).
Both images support the Waveshare ESP32-S3-Touch-AMOLED-1.75C display, speaker, battery readout,
power management and BOOT controls. The board handles all hardware functions.

| Board option | Distribution behavior | INFO display | Merged image |
|---|---|---|---|
| Touch | Swipe to the second page or start from the host. | `ws175c` | `pokeldn-radio-ws175c.bin` |
| Non-touch | If a gift is stored, broadcasting starts three seconds after power-on unless the host sends a command. | `ws175c_notouch` | `pokeldn-radio-ws175c-notouch.bin` |

Updates follow the installed variant. To switch variants at the same version, select the other entry manually.
Keep a copy of your distribution data before flashing. A full image can overwrite stored data and settings.

## Install and update

1. In **Plugins → Sources**, add the complete URL below.

   ```text
   https://raw.githubusercontent.com/jimmyorz/pokeldn/refs/heads/feature/waveshare-amoled-175c/pokeldn-source.json
   ```

2. In **Browse**, find **WS175C Firmware** by jimmyorz. Compare the signing fingerprint with the
   [release notes](https://github.com/jimmyorz/pokeldn/releases), then install and enable the plugin.
3. Connect the board with a USB data cable. In **Board**, select its port and the desired Waveshare 1.75C
   firmware, then confirm installation. Restart pokeldn if the entries do not appear.
4. Install future plugin updates in pokeldn. Updating the plugin replaces the files on the computer.
   Open **Board** and confirm the firmware update separately.

Board labels and descriptions use Traditional Chinese when the selected app language is `zh-TW` or
`zh-Hant` (including regional variants of `zh-Hant`). Other languages use English. Restart pokeldn
after changing the language. The plugin listing stays in English.

## Flash without the plugin

Download one of the two images above from a `ws175c-plugin-<version>` release. Check its SHA-256
against the release notes, confirm the board model, then flash the merged `.bin` at `0x0` with esptool.
Never flash an Actions ZIP or a `.pokeplugin` directly.

## Build and publish

Use `feature/waveshare-amoled-175c` for both workflows. The firmware build uses the fork commit
selected when the workflow starts. Sync upstream changes separately before building if needed.

Normal builds default to `both` and also support
`ws175c` and `ws175c-notouch` individually. For local builds use separate build directories and set
`POKELDN_DISPLAY=WS175C` or `POKELDN_DISPLAY=WS175C-notouch`.

### Signing and permissions

In this fork, configure the `ws175c-release` environment for the release branch. Set the environment
secret `WS175C_SIGNING_KEY` to the complete Ed25519 private key in unencrypted PEM format and the
environment variable `WS175C_FINGERPRINT` to the public fingerprint reported by pokeldn.
These values are needed only for publication. Keep the key outside the repository, back it up
offline and use the same key for future versions.

To create a new dedicated key, run the following from the repository root with pycryptodome installed.
If the file already exists, the command reads it and prints its fingerprint.

```bash
umask 077
python - <<'PY'
import base64
from pathlib import Path
from pokeldn.app import plugin_store
key = plugin_store.signing_key(str(Path.home() / "ws175c-signing.pem"), create=True)
print(plugin_store.fingerprint(base64.b64encode(key.public_key().export_key(format="raw"))))
PY
```

Allow the release workflow to create releases and commit the two JSON files at the branch root.
If the repository or branch is renamed, update the source URL, plugin updates URL and workflows.

### Release steps

1. Run the WS175C build with `plugin_build` selected. It overrides `variant` and builds both images
   without publishing. The fourth number starts at 1 for each three-part firmware version in the fork and
   advances only when a matching release tag exists. For example, test builds use `1.16.0.1` until
   `ws175c-plugin-1.16.0.1` is tagged. The next build uses `1.16.0.2`, and `1.16.1`
   starts at `1.16.1.1`. Only the CI workspace changes. Run numbers remain in the build metadata.
2. In **Publish WS175C Plugin**, enter the successful build run ID and leave `publish` off to verify
   the artifact. Check the run, commits, artifact ID and hashes. Run again with the same ID and
   select `publish` to release. Verification and signing both check the next available version.
   If another build has already claimed it, start a new firmware build and use its new run ID.
3. The release contains the signed plugin and both merged images. The images match `radio.bin`
   and `radio-notouch.bin` inside the package. Its `build.json` records the firmware commit, the
   packaging commit, build run, artifact and hashes. The release tag points to the packaging commit.
4. After checking the published package digest, the workflow commits `pokeldn-source.json` and
   `ws175c.json` together. GitHub Raw may cache the previous files. If only the catalog job fails,
   check permissions and the current version before rerunning the failed job.

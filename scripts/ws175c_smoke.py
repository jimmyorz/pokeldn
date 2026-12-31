"""Offline publication rehearsal with a real build.zip, run.json and artifact.json and tags.txt in cwd."""
import base64
import functools
import http.server
import json
import os
import tempfile
import threading
import zipfile
from pathlib import Path
from unittest.mock import patch

from ws175c_release import (ARTIFACT, VARIANTS, ECC, SOURCE, board, check_image, check_version, package,
                            plugin_sources, plugin_store, prepare)
from scripts.ws175c_version import PREFIX, next_version
from pokeldn import plugins
from pokeldn.app import i18n, paths, plugin_updates, update


def reject_invalid_builds(root, image, version, tags):
    base, revision = version.rsplit(".", 1)
    for invalid in (base, version + "-ws1", version + "-touch", version + ".1",
                    base + ".0", base + "." + str(int(revision) + 1)):
        try:
            check_version(invalid, tags)
        except ValueError:
            continue
        raise AssertionError(f"Accepted invalid version {invalid}")
    for offset in (0, 0x10000):
        damaged = bytearray(image.read_bytes())
        damaged[offset + 12] = 5  # ESP32-C3
        bad = root / "wrong-chip.bin"
        bad.write_bytes(damaged)
        try:
            check_image(bad, tags, "ws175c")
        except ValueError as error:
            assert "ESP32-S3" in str(error)
        else:
            raise AssertionError("Accepted an image for a different chip")


def check_revisions():
    tags = ["v9.9.9", PREFIX + "1.15.0.35"]
    for _ in range(2):
        assert next_version("1.16.0", tags) == "1.16.0.1"
    tags += [PREFIX + "1.16.0.10", PREFIX + "1.16.0.9"]
    assert next_version("1.16.0", tags) == "1.16.0.11"
    assert next_version("1.16.1", tags) == "1.16.1.1"
    for invalid in ("1.16.0.10", "1.16.0.12", "1.15.0.36"):
        try:
            check_version(invalid, tags)
        except ValueError:
            continue
        raise AssertionError(f"Accepted stale or skipped version {invalid}")


def exercise(root):
    check_revisions()
    folder = root / "input"
    folder.mkdir()
    run = json.loads(Path("run.json").read_text())
    artifact = json.loads(Path("artifact.json").read_text())
    meta = prepare(folder, Path("build.zip"), run, artifact)
    reject_invalid_builds(root, folder / "radio.bin", meta["version"], Path("tags.txt").read_text().splitlines())
    key = ECC.generate(curve="Ed25519")
    fingerprint = plugin_store.fingerprint(base64.b64encode(key.public_key().export_key(format="raw")))
    signed = package(folder, meta, key, fingerprint, root)
    pkg = plugin_store.read(str(signed))
    with zipfile.ZipFile(signed) as z:
        for suffix, display in VARIANTS.items():
            radio = f"radio{suffix}.bin"
            raw = root / f"{ARTIFACT}{suffix}.bin"
            assert z.read(radio) == (folder / radio).read_bytes() == raw.read_bytes()
            assert board.image_kind(str(raw)) == "radio_" + display
        files = {n: z.read(n) for n in z.namelist()}
    files["radio.bin"] += b"!"
    try:
        plugin_store.verify(pkg.id, pkg.version, files)
    except plugin_store.PackageError:
        pass
    else:
        raise AssertionError("Tampered image accepted")

    # A local HTTP server supplies the exact generated files. No public source or serial port.
    handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(root))
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        latest = json.loads((root / "catalog/ws175c.json").read_text())
        routes = {SOURCE: "catalog/pokeldn-source.json", latest["url"]: signed.name,
                  "https://raw.githubusercontent.com/jimmyorz/pokeldn/refs/heads/feature/waveshare-amoled-175c/ws175c.json": "catalog/ws175c.json"}
        original = update._open

        def local(url, timeout=30):
            return original(f"http://127.0.0.1:{server.server_port}/{routes[url]}", timeout)

        with patch.object(update, "_open", local), patch.object(paths, "DATA", root / "data"):
            source = plugin_sources.add(SOURCE)
            assert SOURCE in plugin_sources.followed()
            entry = source.entry(pkg.id)
            assert entry.name == pkg.name == "WS175C Firmware"
            assert entry.description == pkg.description and entry.description.isascii()
            assert entry.version == pkg.version and entry.api == (1, 15)
            first = plugin_updates.Available(entry.id, entry.version, entry.download,
                                             sha256=entry.sha256, source=SOURCE)
            initial = plugin_store.read(str(plugin_updates.download(first, root / "first")))
            assert initial.id == entry.id and plugin_store.trust(initial) == "new"
            plugin_sources.check_author(initial, SOURCE)
            plugin_store.install(initial, SOURCE)
            assert plugin_store.origin(plugin_store.installed(pkg.id)) == SOURCE
            # Simulate an older, already accepted package, using the same test key.
            manifest = folder / "plugin.toml"
            manifest.write_text(manifest.read_text().replace(pkg.version, "0.0.1"))
            old = plugin_store.pack(str(folder), str(root / "old.pokeplugin"), key)
            plugin_store.install(old, SOURCE)
            (paths.DATA / "settings.json").write_text(json.dumps({"plugins": [pkg.id]}))
            found = plugins.reload()
            candidate = plugin_updates.check(found, [source])[pkg.id]
            assert candidate.sha256 == entry.sha256 and candidate.source == SOURCE
            fallback = plugin_updates.check(found)[pkg.id]
            assert fallback.download == candidate.download and fallback.page == latest["page"]
            downloaded = plugin_store.read(str(plugin_updates.download(candidate, root / "download")))
            assert plugin_store.trust(downloaded) == "same" and downloaded.id == pkg.id
            plugin_sources.check_author(downloaded, SOURCE)
            plugin_store.install(downloaded, SOURCE)
            loaded = plugins.reload()
            assert next(p for p in loaded if p.id == pkg.id).version == pkg.version
            assert not plugin_updates.check(loaded, [source])
            base, revision = pkg.version.rsplit(".", 1)
            for suffix, display in VARIANTS.items():
                fw = plugins.firmware(display)
                assert fw.sprite is None and fw.plugin == pkg.id
                info = board.Identity("", "", 0, f"pokeldn-radio esp32s3 version={base} display={display}", 1)
                assert info.kind == "radio_" + display
                assert sum(f.kind == info.kind for f in board.firmwares()) == 1
                selected = board.image_for(info.kind, info.chip)
                assert Path(selected).name == f"radio{suffix}.bin"
                assert board.image_kind(selected) == info.kind
                assert board.update_for(base, info.kind, info.chip) == pkg.version
                assert not board.update_for(pkg.version, info.kind, info.chip)
                assert not board.update_for(base, info.kind, "ESP32-C3")
                assert not board.update_for(f"{base}.{int(revision) + 1}", info.kind, info.chip)
            for locale, labels in (("en", ("Touch", "Non-touch")),
                                   ("zh-TW", ("觸控版", "非觸控版")),
                                   ("zh-Hant", ("觸控版", "非觸控版")),
                                   ("zh-Hant-TW", ("觸控版", "非觸控版")),
                                   ("ja", ("Touch", "Non-touch"))):
                with patch.object(i18n, "locale", return_value=locale, create=True):
                    plugins.reload()
                    for display, label in zip(VARIANTS.values(), labels):
                        fw = plugins.firmware(display)
                        assert label in fw.name and fw.summary.isascii() == label.isascii()
                        assert board.image_kind(fw.image) == "radio_" + display
        server.shutdown()
    print("PASS", pkg.id, pkg.version, meta["sha256"])


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Smoke tests require Python assertions")
    os.environ.pop("POKELDN_PLUGINS", None)
    with tempfile.TemporaryDirectory() as tmp:
        exercise(Path(tmp))

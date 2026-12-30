"""Package both WS175C variants from one verified build with pokeldn's own signing and catalog APIs."""
import hashlib
import json
import os
import re
import struct
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from Crypto.PublicKey import ECC
from gui import board
from pokeldn.app import plugin_sources, plugin_store
from scripts import plugin_source

REPO = "jimmyorz/pokeldn"
BRANCH = "feature/waveshare-amoled-175c"
ARTIFACT = "pokeldn-radio-ws175c"
VARIANTS = {"": "ws175c", "-notouch": "ws175c_notouch"}
PREFIX = "ws175c-plugin-"
BASE = f"https://github.com/{REPO}"
SOURCE = "https://raw.githubusercontent.com/jimmyorz/pokeldn/refs/heads/feature/waveshare-amoled-175c/pokeldn-source.json"
TEMPLATE = ROOT / "plugins/ws175c"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def check_version(version, run_number):
    require(re.fullmatch(r"(?:(?:0|[1-9][0-9]{0,8})\.){3}[1-9][0-9]{0,8}", version),
            "Expected a four-part numeric Plugin firmware version")
    require(version.rsplit(".", 1)[1] == str(run_number), "Wrong build number")


def check_image(path, run_number, display):
    data = path.read_bytes()
    # WS175C uses IDF single-app-large with the factory app at 0x10000.
    require(data[0x8040:0x8044] == b"\xaa\x50\0\0" and
            struct.unpack_from("<II", data, 0x8044) == (0x10000, 0x177000)
            and len(data) <= 0x187000, "Unexpected factory partition")
    for start, limit in ((0, 0x8000), (0x10000, len(data))):
        header = data[start:start + 24]
        require(len(header) == 24 and header[0] == 0xe9 and 1 <= header[1] <= 16
                and header[12:14] == b"\x09\0" and header[23] == 1, "Expected ESP32-S3 image")
        end = start + 24
        for _ in range(header[1]):
            require(end + 8 <= limit, "Truncated segment")
            end += 8 + struct.unpack_from("<I", data, end + 4)[0]
        end = (end + 16) & ~15
        require(end + 32 <= limit and hashlib.sha256(data[start:end]).digest() == data[end:end+32],
                "Invalid ESP-IDF image digest")
        if start:
            require(end + 32 == limit, "Unexpected trailing data")
    project, version = board.image_info(str(path))
    require(data[0x10020:0x10024] == struct.pack("<I", board.APP_DESC_MAGIC)
            and data[0x10030:0x10050].split(b"\0")[0] == version.encode()
            and data[0x10050:0x10070].split(b"\0")[0] == b"pokeldn_radio"
            and project == "pokeldn_radio" and board.image_kind(str(path)) == "radio_" + display
            and re.search(rb"pokeldn-radio esp32s3 version=%s [^\0]* display=" + display.encode() + rb"(?: |\0)",
                          data[0x10000:]), "Wrong radio or INFO display")
    check_version(version, run_number)
    return version


def prepare(folder, archive, run, artifact):
    require(str(run["id"]) == os.environ["RUN_ID"]
            and run["repository"]["full_name"] == run["head_repository"]["full_name"] == REPO
            and run["repository"]["id"] == run["head_repository"]["id"] == 1513026501
            and run["head_branch"] == BRANCH and run["workflow_id"] == 469624688
            and run["path"] == ".github/workflows/ws175c.yml" and run["event"] == "workflow_dispatch"
            and run["status"] == "completed" and run["conclusion"] == "success", "Unexpected build run")
    source = artifact["workflow_run"]
    require(str(artifact["id"]) == os.environ["ARTIFACT_ID"]
            and artifact["name"] == ARTIFACT and not artifact["expired"]
            and source["repository_id"] == source["head_repository_id"] == run["repository"]["id"]
            and source["id"] == run["id"] and source["head_branch"] == BRANCH
            and source["head_sha"] == run["head_sha"]
            and artifact["digest"] == os.environ["ARTIFACT_DIGEST"]
            == "sha256:" + hashlib.sha256(archive.read_bytes()).hexdigest(),
            "Wrong artifact or archive digest")
    names = [ARTIFACT + suffix + ".bin" for suffix in VARIANTS]
    hashes = {}
    versions = set()
    with zipfile.ZipFile(archive) as z:
        require(sorted(z.namelist()) == sorted(names + ["revisions.txt"])
                and sum(i.file_size for i in z.infolist()) < 2**22, "Unexpected archive contents")
        lines = z.read("revisions.txt").decode().splitlines()
        require(len(lines) == 4 + len(names) and lines[0] == "branch=" + BRANCH
                and re.fullmatch(r"[0-9a-f]{40}", run["head_sha"])
                and lines[1] == "fork=" + run["head_sha"]
                and re.fullmatch(r"upstream=[0-9a-f]{40}", lines[2])
                and lines[3] == f"plugin_run={run['id']}.{run['run_attempt']}",
                "Wrong revisions or stale plugin_build provenance")
        for index, (suffix, display) in enumerate(VARIANTS.items()):
            name = names[index]
            image = z.read(name)
            hashes[name] = hashlib.sha256(image).hexdigest()
            require(lines[4 + index] == hashes[name] + "  " + name, "Wrong binary hash: " + name)
            radio = folder / f"radio{suffix}.bin"
            radio.write_bytes(image)
            versions.add(check_image(radio, run["run_number"], display))
    require(len(versions) == 1, "Mismatched firmware versions")
    version = versions.pop()
    (folder / "plugin.py").write_bytes((TEMPLATE / "plugin.py").read_bytes())
    manifest = (TEMPLATE / "plugin.toml").read_text().replace("@VERSION@", version)
    (folder / "plugin.toml").write_text(manifest)
    meta = dict(version=version, branch=BRANCH, fork=run["head_sha"], upstream=lines[2].split("=")[1], sha256=hashes,
                repository=REPO, workflow=run["workflow_id"], run_number=run["run_number"],
                attempt=run["run_attempt"], run=run["id"], artifact=artifact["id"], archive_digest=artifact["digest"],
                packaging=os.environ["GITHUB_SHA"])
    (folder / "build.json").write_text(json.dumps(meta, indent=2) + "\n")
    return meta


def package(folder, meta, key, fingerprint, out):
    version = meta["version"]
    tag = PREFIX + version
    page = f"{BASE}/releases/tag/{tag}"
    path = out / f"{tag}.pokeplugin"
    pkg = plugin_store.pack(str(folder), str(path), key)
    require(pkg.key and plugin_store.fingerprint(pkg.key) == fingerprint and pkg.version == version,
            "Signing key or version mismatch")
    with zipfile.ZipFile(path) as z:
        for suffix in VARIANTS:
            name = ARTIFACT + suffix + ".bin"
            image = z.read(f"radio{suffix}.bin")
            require(hashlib.sha256(image).hexdigest() == meta["sha256"][name], "Release image mismatch")
            (out / name).write_bytes(image)
    catalog = out / "catalog"
    catalog.mkdir()
    listing = catalog / "pokeldn-source.json"
    plugin_source.main([str(path), "-o", str(listing), "--name", "jimmyorz • WS175C",
                        "--homepage", page, "--download", f"{BASE}/releases/download/{tag}/{{file}}"])
    entry = plugin_sources.parse(SOURCE, listing.read_bytes()).entry(pkg.id)
    require(entry and entry.version == version, "Invalid listing")
    (catalog / "ws175c.json").write_text(json.dumps(dict(version=version, url=entry.download, page=page),
                                                 indent=2) + "\n")
    (out / "notes.md").write_text(
        f"WS175C Firmware {version}\n\n"
        "After updating the plugin, open Board to select and install the firmware.\n\n"
        "For manual installation, flash one merged image at `0x0`. "
        "Use `pokeldn-radio-ws175c.bin` for touch or `pokeldn-radio-ws175c-notouch.bin` for non-touch.\n\n"
        f"- [Firmware build]({BASE}/actions/runs/{meta['run']}) · artifact {meta['artifact']}\n"
        f"- Fork `{meta['fork']}` + upstream `{meta['upstream']}`\n"
        f"- Plugin source `{meta['packaging']}`\n"
        + "".join(f"- {name} SHA-256 `{digest}`\n" for name, digest in meta["sha256"].items())
        + f"- Package SHA-256 `{entry.sha256}`\n- Ed25519 `{fingerprint}`\n")
    return path


if __name__ == "__main__":
    out = Path("dist")
    out.mkdir()
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        meta = prepare(folder, Path("build.zip"), json.loads(Path("run.json").read_text()),
                       json.loads(Path("artifact.json").read_text()))
        for tag in Path("tags.txt").read_text().splitlines():
            if tag.startswith(PREFIX):
                require(board.version_key(meta["version"]) > board.version_key(tag[len(PREFIX):]),
                        f"Firmware must be newer than {tag}")
        package(folder, meta, ECC.import_key(os.environ.pop("SIGNING_KEY")),
                os.environ["FINGERPRINT"], out)
        with open(os.environ["GITHUB_OUTPUT"], "a") as output:
            print("version=" + meta["version"], file=output)

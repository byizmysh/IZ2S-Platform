#!/usr/bin/env python3
"""Install the IZ2S user-space menu on an existing, unmodified KaiHEN SD card."""
import argparse
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import stat
import struct
import sys
import time
import uuid
import zipfile

STATE = "iz2s/addon/install.json"
STOCK = "iz2s/backup/hbmenu.nro"
SHORTCUT = "iz2s/shortcuts/open-kaihen.nro"
LEGACY_SHORTCUT = "switch/kaihen-menu/hbmenu.nro"
STARTUP = "switch/iz2s-startup/iz2s-startup.nro"
ROOT_MENU = "hbmenu.nro"
MODE = "iz2s/config/menu-mode.txt"
PREVIOUS_MODE = "iz2s/addon/menu-mode.txt"
LEGACY_MODE = "dualboot/menu-mode.txt"
MODE_PATHS = (MODE, PREVIOUS_MODE, LEGACY_MODE)
LAUNCHER = "iz2s/iz2s.nro"
MENU_RESOURCES = frozenset(("iz2s/assets/app.iza", "iz2s/assets/app.romfs"))
SPLIT_RUNTIME = "iz2s/assets/split-runtime.izdata"
PREVIOUS_MENU_FILES = (LEGACY_SHORTCUT, "switch/iz2s/iz2s.nro", "switch/iz2s/app.iza", "switch/iz2s/app.romfs")
LEGACY_MENU_RESOURCES = frozenset(("iz2s/izlauncher.iza", "iz2s/izlauncher.romfs"))
MODES = ("dual",)
PREFERENCES = ("dual", "iz2s", "kaihen")
MAX_FILE = 256 * 1024 * 1024
BASE = Path(__file__).resolve().parent.parent

class AddonError(Exception):
    pass

def sha(data):
    return hashlib.sha256(data).hexdigest()

def identity(data):
    return {"bytes": len(data), "sha256": sha(data)}

def read_json(path):
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        raise AddonError(f"Cannot read {path.name}: {e}") from e

def relative(name):
    if not isinstance(name, str) or not name or "\\" in name or ":" in name:
        raise AddonError("Invalid relative file name")
    p = PurePosixPath(name)
    if p.is_absolute() or any(v in ("", ".", "..") for v in name.split("/")):
        raise AddonError(f"Unsafe file name: {name}")
    return p

def safe_path(root, name):
    p = root.joinpath(*relative(name).parts)
    # Do not follow links even if they currently resolve inside the SD card.
    for candidate in [p, *p.parents]:
        if candidate == root.parent:
            break
        if candidate.is_symlink():
            raise AddonError(f"Symbolic links are not supported: {name}")
    return p

def read_file(root, name, optional=False):
    p = safe_path(root, name)
    if not p.exists() and optional:
        return None
    if not p.is_file() or p.stat().st_size > MAX_FILE:
        raise AddonError(f"Missing, oversized or non-regular file: {name}")
    # O_NOFOLLOW also protects the final component during open.
    try:
        fd = os.open(p, os.O_RDONLY | os.O_NOFOLLOW)
        with os.fdopen(fd, "rb") as f:
            if not stat.S_ISREG(os.fstat(f.fileno()).st_mode):
                raise AddonError(f"Not a regular file: {name}")
            data = f.read(MAX_FILE + 1)
    except OSError as e:
        raise AddonError(f"Cannot read {name}: {e}") from e
    if len(data) > MAX_FILE:
        raise AddonError(f"File is too large: {name}")
    return data

def nro(data):
    if len(data) < 128 or data[16:20] != b"NRO0":
        raise AddonError("Invalid NRO header")
    size = struct.unpack_from("<I", data, 24)[0]
    if not 128 <= size <= len(data):
        raise AddonError("Invalid NRO length")
    end = 0
    for at in (32, 40, 48):
        offset, length = struct.unpack_from("<II", data, at)
        if offset < end or offset + length > size:
            raise AddonError("Invalid NRO segment bounds")
        end = offset + length
    if end != size:
        raise AddonError("Invalid NRO segment end")
    mod = struct.unpack_from("<I", data, 4)[0]
    if mod + 28 > size or data[mod:mod + 4] != b"MOD0":
        raise AddonError("Invalid MOD0 header")
    return size

def writable(name):
    relative(name)
    return name in (ROOT_MENU, LAUNCHER, SHORTCUT, STARTUP, "iz2s/vu-split-persist-off.flag") or \
        name in PREVIOUS_MENU_FILES or \
        name in MENU_RESOURCES or name == SPLIT_RUNTIME or name in LEGACY_MENU_RESOURCES or \
        name.startswith(("iz2s/licenses/", "iz2s/modules/"))

def mode_file(record):
    name = record.get("modeFile", LEGACY_MODE)
    if name not in MODE_PATHS:
        raise AddonError("Unsupported menu settings path")
    return name

def load_payload(base):
    manifest = read_json(base / "payload.json")
    if manifest.get("format") != "iz2s.kaihen-addon.v1" or manifest.get("defaultVariant") != "kaihen-addon":
        raise AddonError("Unsupported add-on manifest")
    if mode_file(manifest) != MODE:
        raise AddonError("This package does not use the current IZ2S layout")
    files = manifest.get("files", {})
    required = {ROOT_MENU, LAUNCHER, SHORTCUT, STARTUP} | MENU_RESOURCES
    if manifest.get("splitRuntimeRequired"):
        required = required | {SPLIT_RUNTIME}
    if not isinstance(files, dict) or not required.issubset(files):
        raise AddonError("Incomplete add-on package")
    data = {}
    folded = set()
    for name, row in files.items():
        if not (name in required or name == "iz2s/vu-split-persist-off.flag" or
                name.startswith("iz2s/licenses/")) or name.casefold() in folded:
            raise AddonError(f"Forbidden or duplicate payload file: {name}")
        relative(name)
        folded.add(name.casefold())
        if row.get("onlyIfMissing") and name != "iz2s/vu-split-persist-off.flag":
            raise AddonError("Required add-on files cannot bypass replacement")
        b = read_file(base / "payload", name)
        if identity(b) != {k: row[k] for k in ("bytes", "sha256")}:
            raise AddonError(f"Add-on integrity check failed: {name}")
        data[name] = b
    for name in (ROOT_MENU, LAUNCHER, SHORTCUT, STARTUP):
        nro(data[name])
    return manifest, data

def inspect_upstream(archive):
    """Inspect an explicit archive without extracting or changing any HEN file.

    This validates packaging, not runtime compatibility of a future release.
    It intentionally does not reject a release merely because its number changed.
    """
    archive = Path(archive)
    rows = {}
    with zipfile.ZipFile(archive) as z:
        folded = set()
        total = 0
        for info in z.infolist():
            if info.is_dir():
                continue
            relative(info.filename)
            mode = info.external_attr >> 16
            if stat.S_ISLNK(mode) or info.filename.casefold() in folded:
                raise AddonError("Archive contains links or duplicate names")
            folded.add(info.filename.casefold())
            total += info.file_size
            if info.file_size > MAX_FILE or total > 512 * 1024 * 1024:
                raise AddonError("Archive is too large")
            if info.filename.startswith("sdcard/"):
                rows[info.filename[7:]] = z.read(info)
    required = {ROOT_MENU, "kaihen/system.json",
                "kaihen/bin/hen/main", "kaihen/bin/ro/main", "kaihen/bin/game/main", "kaihen/bin/attach/subsdk"}
    if not required.issubset(rows) or not (
            "kaihen/bin/bootstrap.bin" in rows or "kaihen/bootstrap.bin" in rows):
        raise AddonError("This KaiHEN archive has an unsupported layout")
    nro(rows[ROOT_MENU])
    for name in ("kaihen/bin/hen/main", "kaihen/bin/ro/main", "kaihen/bin/game/main", "kaihen/bin/attach/subsdk"):
        if not rows[name].startswith(b"NSO0"):
            raise AddonError(f"Unsupported component format: {name}")
    try:
        system = json.loads(rows["kaihen/system.json"])
    except ValueError as e:
        raise AddonError("Invalid KaiHEN system.json") from e
    components = system.get("components")
    if not isinstance(components, list) or not components:
        raise AddonError("Unsupported KaiHEN library manifest")
    listed = set()
    for component in components:
        for item in component.get("files", []):
            name = item.get("path", "")
            relative(name)
            if not name.startswith("kaihen/lib/") or name in listed or name not in rows:
                raise AddonError("Invalid or missing library in the KaiHEN manifest")
            listed.add(name)
            if sha(rows[name]) != item.get("sha256") or len(rows[name]) != item.get("size"):
                raise AddonError(f"Upstream library integrity check failed: {name}")
            nro(rows[name])
    if not listed or {n for n in rows if n.startswith("kaihen/lib/")} != listed:
        raise AddonError("KaiHEN library inventory does not match system.json")
    # Full byte comparison below includes the manifest and all shipped libraries.
    lock = {"format": "iz2s.upstream-files.v1", "version": str(system.get("version", "unknown")),
            "archive": {"name": archive.name, **identity(archive.read_bytes())},
            "files": {name: identity(data) for name, data in rows.items()
                      if name == ROOT_MENU or name.startswith("kaihen/")},
            "consoleVerified": False}
    return lock

def load_lock(base, archive=None):
    lock = inspect_upstream(archive) if archive else read_json(base / "upstream-lock.json")
    if lock.get("format") != "iz2s.upstream-files.v1":
        raise AddonError("Unsupported upstream identity record")
    rows = lock.get("files", {})
    required = {ROOT_MENU, "kaihen/system.json", "kaihen/bin/game/main",
                "kaihen/bin/hen/main", "kaihen/bin/ro/main", "kaihen/bin/attach/subsdk"}
    if not isinstance(rows, dict) or not required.issubset(rows) or not (
            "kaihen/bin/bootstrap.bin" in rows or "kaihen/bootstrap.bin" in rows):
        raise AddonError("Incomplete upstream identity record")
    for name in rows:
        relative(name)
        if name != ROOT_MENU and not name.startswith("kaihen/"):
            raise AddonError("Unexpected upstream identity path")
    return lock

def check_environment(sd, lock):
    mismatches = []
    for name, row in lock["files"].items():
        if name == ROOT_MENU:
            continue
        data = read_file(sd, name, optional=True)
        if data is None or identity(data) != row:
            mismatches.append(name)
    if mismatches:
        raise AddonError("Install the matching official KaiHEN files first. The add-on does not write system files. "
                         "Missing/different: " + ", ".join(mismatches[:8]))

def sd_root(value):
    p = Path(value).absolute()
    if p.is_symlink() or not p.is_dir() or p.resolve() == Path("/"):
        raise AddonError("Choose an existing SD root, not a symlink or /")
    for q in p.parents:
        if q.is_symlink():
            raise AddonError("SD path contains a symbolic link")
    return p.resolve()

def sync_dir(p):
    fd = os.open(p, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)

def atomic_write(sd, name, data):
    p = safe_path(sd, name)
    p.parent.mkdir(parents=True, exist_ok=True)
    safe_path(sd, name)
    tmp = p.with_name("." + p.name + ".iz2s-" + uuid.uuid4().hex)
    try:
        fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o644)
        with os.fdopen(fd, "wb") as f:
            f.write(data); f.flush(); os.fsync(f.fileno())
        if identity(tmp.read_bytes()) != identity(data):
            raise AddonError(f"Write verification failed: {name}")
        os.replace(tmp, p)
        sync_dir(p.parent)
    finally:
        if tmp.exists():
            tmp.unlink()

@contextmanager
def installation_lock(sd):
    path = safe_path(sd, "iz2s/addon/install.lock")
    path.parent.mkdir(parents=True, exist_ok=True)
    import fcntl
    fd = os.open(path, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
    try:
        try:
            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as e:
            raise AddonError("Another add-on operation is running") from e
        yield
    finally:
        os.close(fd)

def json_bytes(data):
    return (json.dumps(data, indent=2, sort_keys=True) + "\n").encode()

def existing_state(sd):
    data = read_file(sd, STATE, optional=True)
    if data is None:
        return None
    try:
        state = json.loads(data)
    except ValueError as e:
        raise AddonError("Invalid add-on state; inspect it before replacing anything") from e
    if state.get("format") != "iz2s.addon-install.v1":
        raise AddonError("Unsupported add-on state")
    return state

def stock_menu(sd, lock, state, archive=None):
    current = read_file(sd, ROOT_MENU, optional=True)
    if current is not None and identity(current) == lock["files"][ROOT_MENU]:
        nro(current)
        return current
    if state and (current is None or identity(current) == state.get("entry")):
        row = state.get("originalMenu", {})
        paths = [STOCK, SHORTCUT, LEGACY_SHORTCUT]
        if row.get("path", "").startswith("iz2s/addon/originals/"):
            paths.append(row["path"])
        for path in paths:
            backup = read_file(sd, path, optional=True)
            if backup is not None and identity(backup) == lock["files"][ROOT_MENU]:
                nro(backup)
                return backup
        if archive is not None:
            with zipfile.ZipFile(archive) as source:
                backup = source.read("sdcard/hbmenu.nro")
            if identity(backup) == lock["files"][ROOT_MENU]:
                nro(backup)
                return backup
    raise AddonError("hbmenu.nro is not the selected upstream menu or this installed IZ2S entry. Nothing was replaced.")

def transaction(sd, changes, *, fail_after=None):
    ident = time.strftime("%Y%m%dT%H%M%SZ", time.gmtime()) + "-" + uuid.uuid4().hex[:8]
    prefix = f"iz2s/addon/transactions/{ident}"
    rows = []
    pending = []
    space = 0
    for name, data in changes:
        before = read_file(sd, name, optional=True)
        if before == data:
            continue
        old_size = len(before) if before is not None else 0
        new_size = len(data) if data is not None else 0
        space += new_size + old_size + max(0, new_size - old_size)
        pending.append((name, data, before))
    if not pending:
        return {"changed": [], "transaction": None}
    space += max(len(data) if data is not None else 0 for _, data, _ in pending) + 1024 * 1024
    if shutil.disk_usage(sd).free < space:
        raise AddonError("Not enough free space for verified staging and rollback copies")
    for name, data, before in pending:
        if before is not None:
            atomic_write(sd, prefix + "/before/" + name, before)
        if data is not None:
            atomic_write(sd, prefix + "/after/" + name, data)
        rows.append({"path": name, "before": identity(before) if before is not None else None,
                     "after": identity(data) if data is not None else None})
    if not rows:
        return {"changed": [], "transaction": None}
    journal = {"format": "iz2s.addon-transaction.v1", "state": "prepared", "files": rows}
    journal_name = prefix + "/journal.json"
    atomic_write(sd, journal_name, json_bytes(journal))
    applied = []
    try:
        for row in rows:
            if row["after"] is not None:
                data = read_file(sd, prefix + "/after/" + row["path"])
                if identity(data) != row["after"]:
                    raise AddonError("Staged data was changed")
            elif identity(read_file(sd, row["path"])) != row["before"]:
                raise AddonError("Obsolete menu file changed during staging")
            # Include this row before writing: an error after rename must also roll back.
            applied.append(row)
            if row["after"] is None:
                target = safe_path(sd, row["path"])
                target.unlink()
                sync_dir(target.parent)
            else:
                atomic_write(sd, row["path"], data)
            if fail_after is not None and len(applied) >= fail_after:
                raise OSError("Simulated interrupted installation")
        journal["state"] = "committed"
        atomic_write(sd, journal_name, json_bytes(journal))
    except BaseException:
        journal["state"] = "rolling-back"
        atomic_write(sd, journal_name, json_bytes(journal))
        for row in reversed(applied):
            if row["before"] is None:
                p = safe_path(sd, row["path"])
                if p.exists(): p.unlink(); sync_dir(p.parent)
            else:
                data = read_file(sd, prefix + "/before/" + row["path"])
                if identity(data) != row["before"]:
                    raise AddonError("Rollback copy is damaged; keep the transaction folder")
                atomic_write(sd, row["path"], data)
        journal["state"] = "rolled-back"
        atomic_write(sd, journal_name, json_bytes(journal))
        try:
            shutil.rmtree(safe_path(sd, prefix + "/after"))
        except OSError:
            pass
        raise
    # The verified new files are now in their final locations. Keep the rollback
    # copies and hashes, but do not retain a second full copy of the new payload.
    cleanup_pending = False
    try:
        staging = safe_path(sd, prefix + "/after")
        if staging.is_dir():
            shutil.rmtree(staging)
    except OSError:
        cleanup_pending = True
    return {"changed": [r["path"] for r in rows], "transaction": journal_name,
            "stagingCleanupPending": cleanup_pending}

def reject_pending(sd):
    directory = safe_path(sd, "iz2s/addon/transactions")
    if directory.exists():
        for p in directory.iterdir():
            if p.is_symlink(): raise AddonError("Transaction directory contains a symbolic link")
            if p.is_dir() and (p / "journal.json").exists():
                name = (p / "journal.json").relative_to(sd).as_posix()
                j = json.loads(read_file(sd, name))
                if j.get("state") not in ("committed", "rolled-back"):
                    raise AddonError(f"An interrupted transaction needs recovery: {name}")

def recover(sd):
    """Restore only interrupted writes whose current bytes are known to the journal."""
    recovered = []
    with installation_lock(sd):
        directory = safe_path(sd, "iz2s/addon/transactions")
        if not directory.exists(): return {"recovered": []}
        for folder in sorted(directory.iterdir()):
            if folder.is_symlink(): raise AddonError("Unsafe transaction directory")
            if not folder.is_dir() or not (folder / "journal.json").exists(): continue
            name = (folder / "journal.json").relative_to(sd).as_posix()
            journal = json.loads(read_file(sd, name))
            if journal.get("state") in ("committed", "rolled-back"): continue
            if journal.get("format") != "iz2s.addon-transaction.v1":
                raise AddonError("Invalid recovery journal")
            prefix = folder.relative_to(sd).as_posix()
            pending = []
            for row in journal["files"]:
                target = row["path"]
                if not (writable(target) or target in (STATE, STOCK, *MODE_PATHS) or
                        target.startswith("iz2s/addon/originals/")):
                    raise AddonError("Recovery journal contains a forbidden target")
                data = read_file(sd, target, optional=True)
                current = identity(data) if data is not None else None
                if current == row["before"]: continue
                if current != row["after"]:
                    raise AddonError(f"File changed outside the interrupted install: {target}")
                previous = None
                if row["before"] is not None:
                    previous = read_file(sd, prefix + "/before/" + target)
                    if identity(previous) != row["before"]:
                        raise AddonError("Recovery copy is damaged")
                pending.append((target, previous))
            # Validate every row before undoing any write.
            for target, previous in reversed(pending):
                if previous is None:
                    p = safe_path(sd, target); p.unlink(); sync_dir(p.parent)
                else:
                    atomic_write(sd, target, previous)
            journal["state"] = "rolled-back"
            atomic_write(sd, name, json_bytes(journal))
            recovered.append(name)
    return {"recovered": recovered}

def selected_mode(sd, name=MODE):
    data = read_file(sd, name, optional=True)
    if data is None and name == MODE:
        for older in (MODE + ".bak", PREVIOUS_MODE, LEGACY_MODE):
            data = read_file(sd, older, optional=True)
            if data is not None:
                break
    if data is None: return "dual"
    return {(v+"\n").encode(): v for v in PREFERENCES}.get(data, "invalid")

def verify(base, sd, archive=None):
    manifest, payload = load_payload(base)
    lock = load_lock(base, archive)
    check_environment(sd, lock)
    reject_pending(sd)
    state = existing_state(sd)
    stock_menu(sd, lock, state, archive)
    return {"filesVerified": True, "kaihenVersion": lock["version"],
            "addonVersion": manifest["version"], "consoleVerified": False,
            "availableModes": list(MODES), "freeBytes": shutil.disk_usage(sd).free,
            "payloadBytes": sum(len(v) for v in payload.values())}

def install(base, sd, archive=None, *, mode=None, fail_after=None):
    if mode is not None and mode not in MODES:
        raise AddonError("Unsupported menu mode")
    manifest, payload = load_payload(base)
    lock = load_lock(base, archive)
    check_environment(sd, lock)
    with installation_lock(sd):
        reject_pending(sd)
        state = existing_state(sd)
        settings_path = mode_file(manifest)
        prior_settings = mode_file(state) if state else settings_path
        # A repair after an official update keeps the user's existing choice.
        chosen = mode or (selected_mode(sd, prior_settings) if state else "dual")
        if chosen not in PREFERENCES:
            raise AddonError("Invalid menu mode setting; reinstall DualBoot to reset the choice")
        original = stock_menu(sd, lock, state, archive)
        root_before = read_file(sd, ROOT_MENU, optional=True)
        prior_payload = state.get("payload", {}) if state else {}
        previous_tile = read_file(sd, STARTUP, optional=True)
        if previous_tile not in (None, payload[STARTUP]) and not (
                prior_payload.get(STARTUP) and addon_identity_matches(previous_tile, prior_payload[STARTUP])):
            raise AddonError("The DualBoot Settings path contains an unrelated file")
        previous_shortcut = read_file(sd, SHORTCUT, optional=True)
        if previous_shortcut not in (None, original, payload[SHORTCUT]):
            prior = prior_payload.get(SHORTCUT) or (state or {}).get("originalMenu")
            if not prior or not addon_identity_matches(previous_shortcut, prior):
                raise AddonError("The KaiHEN menu shortcut path contains an unrelated file")
        changes = [(STOCK, original)]
        managed_payload = {ROOT_MENU: manifest["files"][ROOT_MENU]}
        for name, data in sorted(payload.items()):
            if name == ROOT_MENU:
                continue
            if manifest["files"][name].get("onlyIfMissing"):
                previous = read_file(sd, name, optional=True)
                if previous is not None:
                    if addon_identity_matches(previous, manifest["files"][name]):
                        managed_payload[name] = manifest["files"][name]
                    continue
            changes.append((name, data))
            managed_payload[name] = manifest["files"][name]
        new_state = {"format": "iz2s.addon-install.v1", "variant": "kaihen-addon", "selectedMenu": chosen,
                     "modeFile": settings_path,
                     "version": manifest["version"], "entry": identity(payload[ROOT_MENU]),
                     "upstream": lock, "originalMenu": {"path": STOCK, **identity(original)},
                     "payload": managed_payload,
                     "consoleVerified": False}
        # A manual ZIP update can replace the receipt while leaving the shared
        # shortcut behind. Also recognize an exact copy of our packaged NRO.
        remove_shared = False
        for name in PREVIOUS_MENU_FILES:
            prior = prior_payload.get(name)
            if prior is None and name != LEGACY_SHORTCUT:
                continue
            old = read_file(sd, name, optional=True)
            if old is not None and ((name == LEGACY_SHORTCUT and old == payload[SHORTCUT])
                                    or (prior is not None and addon_identity_matches(old, prior))):
                changes.append((name, None))
                if name == LEGACY_SHORTCUT:
                    remove_shared = True
        # State and resources are durable before activation; root entry is always last.
        changes += [(settings_path, (chosen + "\n").encode("ascii")),
                    (STATE, json_bytes(new_state)), (ROOT_MENU, payload[ROOT_MENU])]
        result = transaction(sd, changes, fail_after=fail_after)
        if remove_shared:
            try:
                safe_path(sd, LEGACY_SHORTCUT).parent.rmdir()
            except OSError:
                pass  # Keep any other files in this directory.
        if read_file(sd, ROOT_MENU) != payload[ROOT_MENU]:
            raise AddonError("Menu activation did not persist")
        check_environment(sd, lock)
        return {"variant": "kaihen-addon", "selectedMenu": chosen, "kaihenVersion": lock["version"],
                "systemFilesUnchanged": True,
                "previousRootSha256": sha(root_before) if root_before is not None else None, **result}

def addon_identity_matches(data, row):
    return identity(data) == {k: row[k] for k in ("bytes", "sha256")}

def restore(sd):
    with installation_lock(sd):
        reject_pending(sd)
        state = existing_state(sd)
        if not state:
            raise AddonError("No IZ2S add-on installation found")
        row = state["originalMenu"]
        if row["path"] != STOCK and not row["path"].startswith("iz2s/addon/originals/"):
            raise AddonError("Invalid original-menu path")
        original = read_file(sd, row["path"])
        if identity(original) != {k: row[k] for k in ("bytes", "sha256")}:
            raise AddonError("Preserved original menu is damaged")
        current = read_file(sd, ROOT_MENU, optional=True)
        if current is not None and identity(current) not in (state["entry"], identity(original)):
            raise AddonError("A different menu is now installed; it will not be overwritten")
        state["selectedMenu"] = "kaihen"
        return {"selectedMenu": "kaihen", **transaction(sd, [(STATE, json_bytes(state)), (ROOT_MENU, original)])}

def status(sd, base, archive=None):
    state = existing_state(sd)
    entry = read_file(sd, ROOT_MENU, optional=True)
    lock = load_lock(base, archive) if archive else state.get("upstream") if state else load_lock(base)
    setting = selected_mode(sd, mode_file(state) if state else MODE)
    menu = "missing"
    if entry:
        menu = setting if state and identity(entry) == state.get("entry") else \
            "kaihen" if identity(entry) == lock["files"][ROOT_MENU] else "other"
    return {"variant": state.get("variant") if state else None, "selectedMenu": menu,
            "kaihenVersion": lock["version"], "consoleVerified": False,
            "modeSetting": setting,
            "originalSaved": bool(state),
            "repairAvailable": bool(state and menu not in PREFERENCES)}

def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("command", choices=("install", "repair", "restore", "recover", "status", "inspect", "verify"))
    p.add_argument("--sd-root", type=sd_root)
    p.add_argument("--package", type=Path, default=BASE)
    p.add_argument("--upstream-archive", type=Path)
    p.add_argument("--mode", choices=MODES)
    args = p.parse_args(argv)
    try:
        if args.command == "inspect":
            if not args.upstream_archive: raise AddonError("--upstream-archive is required")
            result = inspect_upstream(args.upstream_archive)
        else:
            if not args.sd_root: raise AddonError("--sd-root is required")
            if args.command in ("install", "repair"):
                result = install(args.package.resolve(), args.sd_root, args.upstream_archive, mode=args.mode)
            elif args.command == "verify": result = verify(args.package.resolve(), args.sd_root, args.upstream_archive)
            elif args.command == "restore": result = restore(args.sd_root)
            elif args.command == "recover": result = recover(args.sd_root)
            else: result = status(args.sd_root, args.package.resolve(), args.upstream_archive)
        print(json.dumps(result, indent=2))
        return 0
    except (AddonError, OSError, ValueError, KeyError, zipfile.BadZipFile) as e:
        print(f"IZ2S add-on: {e}", file=sys.stderr)
        return 1

if __name__ == "__main__":
    raise SystemExit(main())

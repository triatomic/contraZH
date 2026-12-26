"""Install or restore a sealed local Contra release. Only manifest-owned files are changed."""
import argparse
import contextlib
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import re
import shutil
import stat
import tempfile

AREA = ".contra-release-update"

def digest(path):
    if not path.exists():
        return None
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()

def safe(root, name):
    parts = name.replace("\\", "/").split("/")
    if not name or PureWindowsPath(name).drive or any(
        p in ("", ".", "..") or p.endswith((" ", ".")) or PureWindowsPath(p).is_reserved()
        or re.search(r'[<>:"|?*\x00-\x1f]', p) for p in parts
    ):
        raise ValueError(f"Invalid release path {name!r}")
    if parts[0].lower() == AREA:
        raise ValueError(f"Reserved update path {name}")
    path = root
    for part in parts:
        path = path / part
        plain(path)
    return path

def plain(path):
    if path.is_symlink() or (path.exists() and getattr(path.stat(follow_symlinks=False), "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT):
        raise ValueError(f"Linked release path {path}")

def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))

def atomic_bytes(dest, data):
    dest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=dest.parent, delete=False) as out:
        tmp = Path(out.name)
        try:
            out.write(data)
            out.flush()
            os.fsync(out.fileno())
        except BaseException:
            out.close()
            tmp.unlink(missing_ok=True)
            raise
    try:
        os.replace(tmp, dest)
    finally:
        tmp.unlink(missing_ok=True)

def write(dest, value):
    atomic_bytes(dest, json.dumps(value, sort_keys=True).encode())

def store(area, path, expected):
    if not re.fullmatch(r"[a-f0-9]{64}", expected):
        raise ValueError("Invalid cached object digest")
    dest = area / "objects" / expected
    plain(dest.parent)
    plain(dest)
    if dest.exists() and digest(dest) == expected:
        return
    dest.parent.mkdir(exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=dest.parent, delete=False) as out:
        tmp = Path(out.name)
    try:
        shutil.copyfile(path, tmp)
        if digest(tmp) != expected:
            raise OSError(f"File changed while copying {path}")
        with tmp.open("rb+") as stream:
            os.fsync(stream.fileno())
        os.replace(tmp, dest)
    finally:
        tmp.unlink(missing_ok=True)

def restore_file(area, target, key):
    if key is None:
        target.unlink(missing_ok=True)
        return
    if not isinstance(key, str) or not re.fullmatch(r"[0-9a-f]{64}", key):
        raise ValueError("Damaged update journal")
    blob = area / "objects" / key
    plain(blob.parent)
    plain(blob)
    if digest(blob) != key:
        raise OSError(f"Damaged cached file for {target}")
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=target.parent, delete=False) as out:
        tmp = Path(out.name)
    try:
        shutil.copyfile(blob, tmp)
        with tmp.open("rb+") as stream:
            os.fsync(stream.fileno())
        os.replace(tmp, target)
    finally:
        tmp.unlink(missing_ok=True)

@contextlib.contextmanager
def locked(area):
    import msvcrt
    lock = area / "update.lock"
    plain(lock)
    with lock.open("a+b") as handle:
        if handle.tell() == 0:
            handle.write(b"\0")
            handle.flush()
        handle.seek(0)
        msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
        try:
            yield
        finally:
            handle.seek(0)
            msvcrt.locking(handle.fileno(), msvcrt.LK_UNLCK, 1)

def check_game_closed(game):
    for path in [*game.glob("generals*.exe"), game / "game.dat"]:
        if path.is_file():
            try:
                with path.open("r+b"):
                    pass
            except PermissionError as exc:
                raise OSError(f"Close the game before updating {path.name}") from exc

def manifest(source):
    for n in ("merser", "mercer"):
        candidate = safe(source, f"__ContraUpdater/{n}-release.json")
        if candidate.is_file():
            return candidate
    raise ValueError("Missing sealed release manifest")

def recover(game, area):
    journal = area / "journal.json"
    if not journal.exists():
        return
    record = read(journal)
    for name, old, new in reversed(record["files"]):
        target = safe(game, name)
        actual = digest(target)
        if actual == old:
            continue
        if actual != new:
            raise OSError(f"File edited after interrupted installation: {name}")
        restore_file(area, target, old)
    write(area / "installed.json", record["previous"])
    journal.unlink()

def install(game, source=None, after_file=None):
    game = Path(game).absolute()
    if not game.is_dir():
        raise ValueError(f"Missing game directory {game}")
    for parent in (game, *game.parents):
        plain(parent)
    area = game / AREA
    plain(area)
    area.mkdir(exist_ok=True)
    with locked(area):
        check_game_closed(game)
        for name in ("installed.json", "journal.json"):
            plain(area / name)
        recover(game, area)
        state = area / "installed.json"
        previous = read(state) if state.exists() else {}
        desired = {}
        if source is not None:
            source = Path(source).absolute()
            for parent in (source, *source.parents):
                plain(parent)
            if source == game or source in game.parents or game in source.parents:
                raise ValueError("Source and destination folders overlap")
            seal = manifest(source)
            seal_hash = digest(seal)
            release = read(seal)
            if release["Format"] != 1 or release["Channel"].lower() not in ("merser", "mercer") or not release["Files"]:
                raise ValueError("Invalid release format or channel")
            for item in release["Files"]:
                name = item["Path"].replace("\\", "/")
                key = name.casefold()
                src = safe(source, name)
                value = item["Hash"].lower()
                if key in desired or not isinstance(item["Size"], int) or item["Size"] < 0:
                    raise ValueError(f"Invalid or duplicate release entry {name}")
                if not src.is_file() or src.stat().st_size != item["Size"] or digest(src) != value:
                    raise OSError(f"Release size or checksum mismatch for {name}")
                store(area, src, value)
                desired[key] = (name, value)
            if digest(seal) != seal_hash:
                raise OSError("The release changed during preparation")
        updates = []
        next_state = {}
        for key in sorted(previous.keys() | desired.keys()):
            prior = previous.get(key)
            name = desired[key][0] if key in desired else prior["name"]
            target = safe(game, name)
            old = digest(target)
            if prior and old != prior["installed"]:
                raise OSError(f"Locally edited managed file {name}")
            original = prior["original"] if prior else old
            new = desired[key][1] if key in desired else original
            if key in desired:
                next_state[key] = dict(name=name, original=original, installed=new)
            if old != new:
                if old is not None:
                    store(area, target, old)
                updates.append((name, old, new))
        if not updates and next_state == previous:
            return 0
        check_game_closed(game)
        journal = area / "journal.json"
        write(journal, dict(previous=previous, files=updates))
        try:
            for index, (name, old, new) in enumerate(updates):
                check_game_closed(game)
                target = safe(game, name)
                if digest(target) != old:
                    raise OSError(f"Target changed during installation: {name}")
                restore_file(area, target, new)
                if after_file:
                    after_file(index)
            write(state, next_state)
            journal.unlink()
        except BaseException:
            recover(game, area)
            raise
        return len(updates)

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", type=Path, required=True)
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--release", type=Path)
    action.add_argument("--restore", action="store_true")
    args = parser.parse_args()
    print(f"Updated {install(args.game, args.release)} managed files.")

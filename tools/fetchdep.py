#!/usr/bin/env python3
"""fetchdep - a third-party source tree, fetched at its pinned commit or hash.

    python3 tools/fetchdep.py <pin.json>   print the patched tree's directory,
                                           fetching it first if not cached

A pin sits beside its consumer: {"url": ..., "commit": <40-hex sha>,
"patches": [<paths relative to the pin>]}. CMake builds read the same pin
through tools/fetchdep.cmake; this serves the tiers with no CMake, because
FetchContent_Declare refuses to run under `cmake -P`. An archive pin,
{"url": <.tgz or .zip>, "version": ..., "sha256": <64 hex>}, is a release with no
commit to name; it is refused unless its bytes hash to the pin, and only this
tool reads it. The cache ($FETCHDEP_CACHE, default ~/.cache/fetchdep) is keyed
on the commit and the patches' bytes, or on the sha256. Exit 0 printed a
directory, 2 could not.

@req REG-7
"""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
import zipfile
from pathlib import Path

PIN_CALL = re.compile(
    r"^\s*fetchdep\(\s*\$\{(?:HERE|CMAKE_CURRENT_LIST_DIR)\}/([^)\s]+)\s*\)", re.M)


class FetchError(Exception):
    pass


def _git(*args, cwd):
    r = subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True)
    if r.returncode:
        raise FetchError(f"git {' '.join(args)}: {r.stderr.strip()}")


def _read_pin(pin):
    """(cache key, a function filling a directory with the pinned tree)."""
    try:
        spec = json.loads(pin.read_text())
        url = spec["url"]
        if "sha256" in spec:
            sha256 = spec["sha256"]
            if not re.fullmatch(r"[0-9a-f]{64}", str(sha256)) or "commit" in spec or spec.get("patches"):
                raise FetchError("an archive pin names a 64-hex sha256, and no commit or patches")
            return f"{pin.stem}-{sha256[:12]}", lambda tmp: _unpack(url, sha256, tmp)
        commit = spec["commit"]
        patches = [pin.parent / p for p in spec.get("patches", [])]
        h = hashlib.sha256()
        for p in patches:
            h.update(p.read_bytes())
    except (OSError, ValueError, KeyError, TypeError) as e:
        raise FetchError(f"unreadable pin: {e!r}") from None
    if not isinstance(commit, str) or len(commit) != 40:
        raise FetchError(f"commit must be a full 40-hex sha, got {commit!r}")
    return (f"{pin.stem}-{commit[:12]}-{h.hexdigest()[:12]}",
            lambda tmp: _checkout(url, commit, patches, tmp))


def _unpack(url, sha256, into):
    """The archive at `url` unpacked into `into`, refused unless it hashes to `sha256`."""
    try:
        with urllib.request.urlopen(url, timeout=60) as r:
            data = r.read()
    except OSError as e:
        raise FetchError(f"{url}: {e} (no egress?)") from None
    got = hashlib.sha256(data).hexdigest()
    if got != sha256:
        raise FetchError(f"{url} hashes to {got}, the pin says {sha256}")
    arc = into / ".archive"
    arc.write_bytes(data)
    if url.endswith(".zip"):
        with zipfile.ZipFile(arc) as z:
            z.extractall(into)
    else:
        with tarfile.open(arc) as t:
            extract_tar(t, into)
    arc.unlink()


def _refuse_member(member, into, links):
    """Why a tar member may not be extracted under `into`, or None. Stricter than tarfile's "data" filter, which resolves
    links against the tree: here no name has "..", no link target has "..", is absolute or is a device, and no name is
    read through, or written over, an earlier link (symlink or hardlink). A link then points only below its own directory,
    so nothing, however chained, reaches outside `into`."""
    name = member.name
    parts = Path(name).parts
    if os.path.isabs(name) or ".." in parts:
        return f"{name}: outside the directory"
    if any(parts[:n] in links for n in range(1, len(parts) + 1)):
        return f"{name}: below or over a link"
    if member.isdev():
        return f"{name}: a device or fifo"
    if member.issym() or member.islnk():
        if os.path.isabs(member.linkname) or ".." in Path(member.linkname).parts:
            return f"{name}: a link to an absolute path or with \"..\""
        links.add(parts)
    return None


def extract_tar(tar, into):
    """@req CI-68 `tar` unpacked into `into` with tarfile's "data" filter. Python before 3.11.4 (Debian 12's 3.11.2) has no
    filters, so there the same refusals are made here (_refuse_member), and no setuid, setgid, sticky or group/other write
    bits, owner-only access kept, no owner. Refused, nothing is extracted."""
    if hasattr(tarfile, "data_filter"):
        try:
            tar.extractall(into, filter="data")
        except (tarfile.TarError, OSError) as e:   # a FilterError, or the file system refusing what the filter let through
            raise FetchError(f"archive refused: {e}") from None
        return
    members, links = tar.getmembers(), set()
    for member in members:
        why = _refuse_member(member, into, links)
        if why:
            raise FetchError(f"archive refused: {why}")
        member.mode = ((member.mode & 0o755) | 0o700) if member.isdir() or member.mode & 0o100 else ((member.mode & 0o644) | 0o600)
        member.uid = member.gid = 0
        member.uname = member.gname = ""
    tar.extractall(into, members=members)


def source_dir(pin):
    """The directory holding the pinned, patched tree; fetched if missing."""
    return cached(*_read_pin(Path(pin).resolve()))


def cache_root():
    """$FETCHDEP_CACHE, else ~/.cache/fetchdep."""
    return Path(os.environ.get("FETCHDEP_CACHE", Path.home() / ".cache" / "fetchdep"))


def cached(key, fill):
    """$FETCHDEP_CACHE/<key>, made once by `fill(<empty directory>)`; a failed fill leaves nothing."""
    destination = cache_root() / key
    if destination.is_dir():
        return destination
    destination.parent.mkdir(parents=True, exist_ok=True)
    scratch = Path(tempfile.mkdtemp(prefix=f".{key}-", dir=destination.parent))
    try:
        fill(scratch)
        try:
            scratch.rename(destination)
        except OSError:
            if not destination.is_dir():   # not a concurrent fetch finishing first
                raise
    finally:
        shutil.rmtree(scratch, ignore_errors=True)
    return destination


def _checkout(url, commit, patches, tmp):
    _git("init", "-q", cwd=tmp)
    try:
        _git("fetch", "-q", "--depth", "1", url, commit, cwd=tmp)
    except FetchError as e:
        raise FetchError(f"{e}\n(no egress to {url}?)") from None
    _git("checkout", "-q", "--detach", "FETCH_HEAD", cwd=tmp)
    for p in patches:
        _git("apply", str(p), cwd=tmp)
    shutil.rmtree(tmp / ".git")


def expand_pins(cmake_text, here):
    """A CMakeLists.txt's text with each fetchdep() call's ${<name>_SOURCE_DIR}
    replaced by that pin's directory - what tools/fetchdep.cmake would set -
    for the Python readers of CMakeLists text. `here` is the file's directory."""
    for rel in PIN_CALL.findall(cmake_text):
        pin = Path(here).resolve() / rel
        cmake_text = cmake_text.replace("${%s_SOURCE_DIR}" % pin.stem,
                                        str(source_dir(pin)))
    return cmake_text


def main(argv):
    if argv[:1] in (["-h"], ["--help"]):
        print(__doc__)
        return 0
    if len(argv) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    try:
        print(source_dir(argv[0]))
    except (FetchError, OSError) as e:
        print(f"fetchdep: {argv[0]}: {e}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

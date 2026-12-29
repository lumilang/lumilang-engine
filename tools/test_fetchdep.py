#!/usr/bin/env python3
"""tools/fetchdep.py extract_tar: an archive that stays inside its directory unpacks the same, and every way out is
refused, with tarfile's "data" filter where Python has it and with fetchdep's own checks where it has not (Debian 12's
Python 3.11.2). Both ways run wherever the Python has the filter; 3.11.2 runs the fallback only. @req CI-68"""
import io
import stat
import sys
import tarfile
import tempfile
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import fetchdep  # noqa: E402

FAILS = []


def archive(*members):
    """(name, kind, data/linkname, mode) tuples as a tar the way a release is."""
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w") as tar:
        for name, kind, extra, mode in members:
            info = tarfile.TarInfo(name)
            info.mode = mode
            info.type = kind
            if kind == tarfile.REGTYPE:
                info.size = len(extra)
                tar.addfile(info, io.BytesIO(extra))
            else:
                info.linkname = extra if kind in (tarfile.SYMTYPE, tarfile.LNKTYPE) else ""
                tar.addfile(info)
    buf.seek(0)
    return tarfile.open(fileobj=buf, mode="r")


def unpack(members, filtered):
    """The result of extract_tar on a fresh directory: (files {name: bytes}, modes, error text or None)."""
    with tempfile.TemporaryDirectory() as parent:
        into = Path(parent, "into")
        into.mkdir()
        error = None
        try:
            if filtered:
                fetchdep.extract_tar(archive(*members), into)
            else:
                with mock.patch.object(fetchdep, "tarfile", _NoFilters()):
                    fetchdep.extract_tar(archive(*members), into)
        except fetchdep.FetchError as e:
            error = str(e)
        files = {str(p.relative_to(parent)): p.read_bytes() for p in Path(parent).rglob("*") if p.is_file() and not p.is_symlink()}
        modes = {str(p.relative_to(into)): stat.S_IMODE(p.lstat().st_mode) for p in into.rglob("*") if p.exists() or p.is_symlink()}
        return files, modes, error


class _NoFilters:
    """The tarfile module as Python 3.11.2 has it: everything but `data_filter`."""

    def __getattr__(self, name):
        if name in ("data_filter", "FilterError"):
            raise AttributeError(name)
        return getattr(tarfile, name)


def ways():
    """The two ways, and which one this Python can run as the filter."""
    return [("fallback", False)] + ([("filter", True)] if hasattr(tarfile, "data_filter") else [])


def expect(what, ok):
    if not ok:
        FAILS.append(what)


GOOD = [("pkg", tarfile.DIRTYPE, "", 0o755), ("pkg/a.txt", tarfile.REGTYPE, b"alpha", 0o644),
        ("pkg/run.sh", tarfile.REGTYPE, b"#!/bin/sh\n", 0o777), ("pkg/in", tarfile.SYMTYPE, "a.txt", 0o777),
        ("pkg/hard", tarfile.LNKTYPE, "pkg/a.txt", 0o644)]
REFUSED = {
    "absolute path": [("/etc/evil", tarfile.REGTYPE, b"x", 0o644)],
    "dotdot": [("pkg/../../evil", tarfile.REGTYPE, b"x", 0o644)],
    "symlink out": [("l", tarfile.SYMTYPE, "../evil", 0o777)],
    "symlink absolute": [("l", tarfile.SYMTYPE, "/etc", 0o777)],
    "hardlink out": [("l", tarfile.LNKTYPE, "../evil", 0o644)],
    "device": [("dev", tarfile.CHRTYPE, "", 0o644)],
    "fifo": [("fifo", tarfile.FIFOTYPE, "", 0o644)],
    "overwrite through a chain": [("d", tarfile.DIRTYPE, "", 0o755), ("d/e", tarfile.SYMTYPE, "..", 0o777), ("s", tarfile.SYMTYPE, "d/e/../victim", 0o777), ("s", tarfile.REGTYPE, b"x", 0o644)],
    "hardlink to a symlink": [("s", tarfile.SYMTYPE, "d/e/..", 0o777), ("h", tarfile.LNKTYPE, "s", 0o644), ("h/evil", tarfile.REGTYPE, b"x", 0o644)],
    "below a link": [("d", tarfile.SYMTYPE, ".", 0o777), ("d/e", tarfile.SYMTYPE, "../../x", 0o777)],
}


def main():
    modes_member = [("pkg", tarfile.DIRTYPE, "", 0o000), ("pkg/z", tarfile.REGTYPE, b"x", 0o000)]
    results = {}
    for way, filtered in ways():
        files, modes, error = unpack(GOOD, filtered)
        expect(f"{way}: a plain archive unpacks ({error})", error is None and files.get("into/pkg/a.txt") == b"alpha")
        expect(f"{way}: the link inside is kept", "pkg/in" in modes)
        expect(f"{way}: no group or other write bit, no setuid", all(not mode & 0o7022 for name, mode in modes.items() if name != "pkg/in"))
        expect(f"{way}: an executable stays one", modes.get("pkg/run.sh") == 0o755)
        results[way] = (files, {k: v for k, v in modes.items() if k != "pkg/in"})
        for what, members in REFUSED.items():
            files, _, error = unpack(members, filtered)
            # the data filter may make a name safe instead of refusing it (a leading "/", a link it resolves inside); the
            # fallback refuses all of these. Either way nothing lands outside, which the next check reads.
            expect(f"{way}: {what} is refused ({error})", (error is not None and "refused" in error) or (filtered and what in ("absolute path", "overwrite through a chain")))
            expect(f"{way}: {what} writes nothing beside the directory", not any(not name.startswith("into") for name in files))
        files, modes, error = unpack(modes_member, filtered)
        expect(f"{way}: the owner can read what it unpacked ({error})", error is None and modes.get("pkg/z", 0) & 0o400 and modes.get("pkg", 0) & 0o700 == 0o700)
        files, modes, error = unpack([("pkg", tarfile.DIRTYPE, "", 0o4755), ("pkg/s", tarfile.REGTYPE, b"x", 0o6755)], filtered)
        expect(f"{way}: setuid and setgid are dropped ({error})", error is None and not any(m & 0o7000 for m in modes.values()))
    if len(results) == 2:
        expect("the filter and the fallback unpack the same files and modes", results["filter"] == results["fallback"])
    print("test_fetchdep:", "FAILED" if FAILS else "ok", "(ways: %s)" % ", ".join(w for w, _ in ways()))
    for line in FAILS:
        print("  FAIL", line)
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())

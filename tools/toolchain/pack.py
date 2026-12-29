#!/usr/bin/env python3
"""The tool archives, as Paperboat unpacks them: one top folder, no hard link, no link that leaves it.

pack.py links <folder>                  makes every second name of a file a relative link to the first
pack.py check <folder>                  fails on a hard link and on a link that leaves the folder
pack.py pack <folder> <archive.tar.gz>  writes the folder as the archive's one top folder, and says both sizes
"""

import gzip
import os
import stat
import sys
import tarfile


def walk(top):
    """Every path under top, folders before what is in them, in the same order every time."""
    for folder, folders, files in os.walk(top):
        folders.sort()
        for name in sorted(folders + files):
            yield os.path.join(folder, name)


def links(top):
    names = {}
    for path in walk(top):
        s = os.lstat(path)
        if stat.S_ISREG(s.st_mode) and s.st_nlink > 1:
            names.setdefault((s.st_dev, s.st_ino), []).append(path)
    for same in names.values():
        # the name in bin/ stays the file
        same.sort(key=lambda p: (os.path.dirname(p) != os.path.join(top, "bin"), len(p), p))
        for other in same[1:]:
            os.unlink(other)
            os.symlink(os.path.relpath(same[0], os.path.dirname(other)), other)


def check(top):
    for path in walk(top):
        mode = os.lstat(path).st_mode
        if stat.S_ISLNK(mode):
            to = os.readlink(path)
            reached = os.path.realpath(path)
            if os.path.isabs(to) or not reached.startswith(os.path.realpath(top) + os.sep) or not os.path.exists(path):
                sys.exit(f"{path}: the link to {to} leaves the folder or leads nowhere")
        elif stat.S_ISREG(mode) and os.lstat(path).st_nlink > 1:
            sys.exit(f"{path}: a hard link")
        elif not (stat.S_ISREG(mode) or stat.S_ISDIR(mode)):
            sys.exit(f"{path}: neither a file, a folder nor a link")


def pack(top, archive):
    links(top)
    check(top)
    name = os.path.basename(top)
    size = 0

    def plain(info):
        info.uid = info.gid = 0
        info.uname = info.gname = ""
        if not info.issym():
            info.mode = 0o755 if info.isdir() or info.mode & 0o100 else 0o644
        return info

    with open(archive, "wb") as raw, gzip.GzipFile("", "wb", 9, raw, 0) as squeezed:
        with tarfile.open(fileobj=squeezed, mode="w", format=tarfile.GNU_FORMAT) as tar:
            tar.add(top, name, recursive=False, filter=plain)
            for path in walk(top):
                tar.add(path, os.path.join(name, os.path.relpath(path, top)), recursive=False, filter=plain)
                if stat.S_ISREG(os.lstat(path).st_mode):
                    size += os.lstat(path).st_size
    with tarfile.open(archive) as tar:
        if any(member.islnk() for member in tar):
            sys.exit(f"{archive}: holds a hard link")
    print(f"{os.path.basename(archive)}: {os.path.getsize(archive) / 1e6:.1f} MB, {size / 1e6:.1f} MB unpacked")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "links":
        links(os.path.abspath(sys.argv[2]))
    elif len(sys.argv) == 3 and sys.argv[1] == "check":
        check(os.path.abspath(sys.argv[2]))
    elif len(sys.argv) == 4 and sys.argv[1] == "pack":
        pack(os.path.abspath(sys.argv[2]), sys.argv[3])
    else:
        sys.exit(__doc__)

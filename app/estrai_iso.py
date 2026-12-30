#!/usr/bin/env python3
# Estrae i file di un disco Xbox 360 (XDVDFS) da una ISO.
# Uso: python3 -I estrai_iso.py gioco.iso cartella_destinazione
# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib
import os
import struct
import sys

SECTOR = 2048
XEX_SHA256 = os.environ.get(
    "XEX_SHA256", "12d1e29e4f07fbc559bc1a4988dd6bf346c3d16e30cbf862e2683e862f9fc09e")


def fail(text):
    sys.exit("ERRORE: " + text)


def read_at(f, at, size):
    f.seek(at)
    data = f.read(size)
    if len(data) != size:
        fail("la ISO e' incompleta")
    return data


def find_volume(f):
    # ISO gia' ritagliata, XGD2, XGD3, XGD1.
    for base in (0, 0x0FD90000, 0x02080000, 0x18300000):
        f.seek(base + 32 * SECTOR)
        head = f.read(28)
        if head[:20] == b"MICROSOFT*XBOX*MEDIA":
            return (base,) + struct.unpack("<II", head[20:28])
    fail("non e' una ISO di un disco Xbox 360")


def walk(f, base, sector, size, prefix, out, depth=0):
    if size == 0:
        return
    if size > 16 << 20 or depth > 16:
        fail("ISO rovinata")
    table = read_at(f, base + sector * SECTOR, size)
    stack, seen = [0], set()
    while stack:
        at = stack.pop()
        if at in seen or at + 14 > size:
            continue
        seen.add(at)
        left, right, start, length, attr, n = struct.unpack_from("<HHIIBB", table, at)
        if left == 0xFFFF:
            continue
        name = table[at + 14:at + 14 + n].decode("latin-1")
        if name in ("", ".", "..") or "/" in name or "\\" in name or "\0" in name:
            fail("ISO rovinata: nome di file non valido")
        if attr & 0x10:
            if name.lower() != "$systemupdate":
                walk(f, base, start, length, prefix + name + "/", out, depth + 1)
        else:
            out.append((prefix + name, base + start * SECTOR, length))
        for child in (left, right):
            if child and child != 0xFFFF:
                stack.append(child * 4)


def chunks(f, at, size):
    f.seek(at)
    while size:
        data = f.read(min(size, 1 << 20))
        if not data:
            fail("la ISO e' incompleta")
        size -= len(data)
        yield data


def main():
    if len(sys.argv) != 3:
        sys.exit("uso: estrai_iso.py gioco.iso destinazione")
    iso, target = sys.argv[1:]
    with open(iso, "rb") as f:
        base, root, size = find_volume(f)
        files = []
        walk(f, base, root, size, "", files)
        xex = next((e for e in files if e[0].lower() == "default.xex"), None)
        if not xex:
            fail("nella ISO non c'e' default.xex")
        digest = hashlib.sha256()
        for data in chunks(f, xex[1], xex[2]):
            digest.update(data)
        if digest.hexdigest() != XEX_SHA256:
            fail("non e' la versione del gioco con cui il port e' stato provato "
                 "(Skylanders: Giants, disco nordamericano)")
        total = sum(e[2] for e in files)
        print(f"estraggo {len(files)} file ({total >> 20} MB)", flush=True)
        done, shown = 0, 0
        for path, at, length in files:
            name = "default.xex" if path.lower() == "default.xex" else path
            out = os.path.join(target, name)
            os.makedirs(os.path.dirname(out), exist_ok=True)
            # Un file gia' intero non si rifa'.
            if not (os.path.isfile(out) and os.path.getsize(out) == length):
                with open(out + ".part", "wb") as o:
                    for data in chunks(f, at, length):
                        o.write(data)
                os.replace(out + ".part", out)
            done += length
            percent = done * 100 // max(total, 1)
            if percent >= shown + 10:
                shown = percent - percent % 10
                print(f"  {shown}%", flush=True)


if __name__ == "__main__":
    main()

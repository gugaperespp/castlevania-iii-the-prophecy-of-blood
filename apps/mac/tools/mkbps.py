#!/usr/bin/env python3
"""Gera o patch BPS do hack a partir da ROM original do CV3 (EUA), para o app do Mac.
A ROM nunca vai dentro do app: o app pede a ROM da pessoa, confere o CRC e aplica este patch.

uso: python3 apps/mac/tools/mkbps.py [hack.nes] [saida.bps]
"""
import sys, os, zlib

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(ROOT, "roms", "cv3.nes")
TGT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "CV3_CV1_todas_as_fases.nes")
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "mac", "Resources", "hack.bps")
MIN = 6


def vint(n):
    o = bytearray()
    while True:
        x = n & 0x7F
        n >>= 7
        if n == 0:
            o.append(x | 0x80)
            return o
        o.append(x)
        n -= 1


def matchlen(a, ai, b, bi, lim):
    n = 0
    step = 256
    while n < lim:
        k = min(step, lim - n)
        if a[ai + n:ai + n + k] == b[bi + n:bi + n + k]:
            n += k
            continue
        if k == 1:
            break
        step = max(1, k // 8)
    return n


def encode(src, tgt):
    idx = {}
    for p in range(len(src) - MIN + 1):
        idx.setdefault(src[p:p + MIN], []).append(p)
    out = bytearray(b"BPS1") + vint(len(src)) + vint(len(tgt)) + vint(0)
    lit = bytearray()
    srel = 0

    def flush():
        if lit:
            out.extend(vint(((len(lit) - 1) << 2) | 1))
            out.extend(lit)
            lit.clear()

    i = 0
    T = len(tgt)
    while i < T:
        best, bpos, kind = 0, 0, None
        if i < len(src):
            n = matchlen(src, i, tgt, i, min(len(src), T) - i)
            if n >= MIN:
                best, kind = n, 0
        cands = idx.get(bytes(tgt[i:i + MIN]))
        if cands:
            for p in (cands[:8] + cands[-8:]):
                n = matchlen(src, p, tgt, i, min(len(src) - p, T - i))
                if n > best + 2 or (n > best and kind != 0):
                    best, bpos, kind = n, p, 2
        if kind is None:
            lit.append(tgt[i])
            i += 1
            continue
        flush()
        if kind == 0:
            out.extend(vint(((best - 1) << 2) | 0))
        else:
            out.extend(vint(((best - 1) << 2) | 2))
            d = bpos - srel
            out.extend(vint((abs(d) << 1) | (1 if d < 0 else 0)))
            srel = bpos + best
        i += best
    flush()
    out += zlib.crc32(src).to_bytes(4, "little") + zlib.crc32(tgt).to_bytes(4, "little")
    out += zlib.crc32(out).to_bytes(4, "little")
    return bytes(out)


def decode(patch, src):
    p = 4

    def rd():
        nonlocal p
        d, s = 0, 1
        while True:
            x = patch[p]; p += 1
            d += (x & 0x7F) * s
            if x & 0x80:
                return d
            s <<= 7
            d += s
    ss, ts, ms = rd(), rd(), rd()
    p += ms
    tgt = bytearray()
    sr = tr = 0
    end = len(patch) - 12
    while p < end:
        d = rd(); cmd = d & 3; n = (d >> 2) + 1
        if cmd == 0:
            tgt += src[len(tgt):len(tgt) + n]
        elif cmd == 1:
            tgt += patch[p:p + n]; p += n
        elif cmd == 2:
            o = rd(); sr += -(o >> 1) if o & 1 else (o >> 1)
            tgt += src[sr:sr + n]; sr += n
        else:
            o = rd(); tr += -(o >> 1) if o & 1 else (o >> 1)
            for _ in range(n):
                tgt.append(tgt[tr]); tr += 1
    assert len(tgt) == ts
    return bytes(tgt)


if __name__ == "__main__":
    src = open(SRC, "rb").read()
    tgt = open(TGT, "rb").read()
    patch = encode(src, tgt)
    assert decode(patch, src) == tgt, "patch nao reproduz o hack"
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    open(OUT, "wb").write(patch)
    print(f"patch {len(patch)} bytes  -> {OUT}")
    print(f"crc da ROM original sem cabecalho: {zlib.crc32(src[16:]):08x}")

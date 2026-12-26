#!/usr/bin/env python3
"""Subtracts every 24-bit WAV in one saved ZIP from the same WAV in another, lined up in time, and prints what is left.
Use: subtract.py web.zip new.zip"""
import struct, sys, zipfile, numpy as np
A, B = [zipfile.ZipFile(p) for p in sys.argv[1:3]]
def wav(z, n):
    b = z.read(n); i = 12
    while True:
        k, l = b[i:i + 4], struct.unpack('<I', b[i + 4:i + 8])[0]
        if k == b'fmt ': f = struct.unpack('<HHIIHH', b[i + 8:i + 24])
        if k == b'data': d = np.frombuffer(b, np.uint8, l // 3 * 3, i + 8).reshape(-1, 3); break
        i += 8 + l + (l & 1)
    if f[5] != 24: sys.exit('Save as 24-bit first.')
    return f[2], ((d[:, 0].astype(np.int32) << 8 | d[:, 1].astype(np.int32) << 16 | d[:, 2].astype(np.int32) << 24) >> 8).reshape(-1, 2) / 2**23
rms = lambda x: np.sqrt(np.mean(x * x)); db = lambda d, a: 20 * np.log10(max(rms(d), 1e-12) / max(rms(a), 1e-9))
for n in (n for n in A.namelist() if n.endswith('.wav')):
    r, a = wav(A, n); r2, b = wav(B, n)
    if r != r2 or a.shape != b.shape: print(n, 'has another rate or length'); continue
    m = min(len(a), 2**21); N = 2 * m; c = np.fft.irfft(np.fft.rfft(a[:m].sum(1), N) * np.conj(np.fft.rfft(b[:m].sum(1), N))); k = int(np.argmax(c)); k = k - N if k > m else k
    a, b = a[max(k, 0):len(a) + min(k, 0)], b[max(-k, 0):len(b) - max(k, 0)]; d = a - b; s = [db(d[i:i + r], a[i:i + r]) for i in range(r, len(a) - r, r) if rms(a[i:i + r]) > 1e-3]
    print(f'{n}: first is {k} samples later; difference, second by second: middle {np.median(s):.1f} dB, worst {max(s):.1f} dB')

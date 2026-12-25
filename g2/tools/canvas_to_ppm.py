#!/usr/bin/env python3
"""Convert a pigeon_sdr_daemon sdr-canvas.shm to a PPM (and print header/lock info).

Layout (canvas_shm.h): 64-byte odji_canvas_hdr_t then 640*360 u32 pixels.
hdr = magic,w,h,seq,mode,freq_mhz,signal_db(i32),ant_sel,hsync_score, reserved[7].
Pixel u32 byte order is probed; pass 'bgr' to swap R/B if colours look off.
"""
import sys, struct
d = open(sys.argv[1], "rb").read()
out = sys.argv[2] if len(sys.argv) > 2 else None
order = sys.argv[3] if len(sys.argv) > 3 else "rgb"
W, H = 640, 360
magic, w, h, seq, mode, freq, sig, ant, hs = struct.unpack_from("<IIIIIiIiI".replace("i", "I", 0), d, 0) \
    if False else struct.unpack_from("<IIIIIIiII", d, 0)
# ^ magic,w,h,seq,mode,freq_mhz,signal_db(i32),ant_sel,hsync_score
print(f"magic={magic:#x} w={w} h={h} seq={seq} mode={mode}(0=dig,1=analog,2=scan) "
      f"freq={freq}MHz signal_db={sig} hsync_score={hs}")
if magic == 0:
    print("WARNING: magic=0 — daemon never published a frame (no data / no lock attempt)")
po = 64
if out:
    f = open(out, "wb"); f.write(b"P6\n%d %d\n255\n" % (W, H))
    nonblack = 0
    for i in range(W * H):
        p = struct.unpack_from("<I", d, po + 4 * i)[0]
        b0, b1, b2 = p & 0xFF, (p >> 8) & 0xFF, (p >> 16) & 0xFF
        r, g, b = (b2, b1, b0) if order == "bgr" else (b0, b1, b2)
        if p & 0xFFFFFF:
            nonblack += 1
        f.write(bytes((r, g, b)))
    f.close()
    print(f"wrote {out}  ({nonblack}/{W*H} non-black px = {100*nonblack//(W*H)}%)")

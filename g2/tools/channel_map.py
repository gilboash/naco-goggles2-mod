#!/usr/bin/env python3
"""Map 5.8 GHz analog channels to G2 radio channel numbers (nf).

freq = 5470.5 + (nf - 2284): the G3 numbering. On G2 it is checked only near 2560 and 2626.
"fits" columns: offset in MHz from the two channels DJI's search uses.
"""
BANDS = {
    "Raceband": (5658, 5695, 5732, 5769, 5806, 5843, 5880, 5917),
    "A": (5865, 5845, 5825, 5805, 5785, 5765, 5745, 5725),
    "B": (5733, 5752, 5771, 5790, 5809, 5828, 5847, 5866),
    "E": (5705, 5685, 5665, 5645, 5885, 5905, 5925, 5945),
    "F": (5740, 5760, 5780, 5800, 5820, 5840, 5860, 5880),
}
STOCK = (2560, 2626)

def freq(nf): return 5470.5 + (nf - 2284)
def nf(mhz): return 2284 + (mhz - 5470)          # same rule as G3/N3 and naco_channels.h; 0.5 MHz above the channel

def main():
    print(f"{'ch':<12}{'MHz':>6}{'nf':>6}{'hex':>8}" + "".join(f"{f'vs {s}':>10}" for s in STOCK) + "  near stock")
    for b, chans in BANDS.items():
        for i, f in enumerate(chans, 1):
            off = [f - freq(s) for s in STOCK]
            best = min(abs(o) for o in off)
            tag = "good" if best <= 4 else "edge" if best <= 7.7 else "-"
            name = f"R{i}" if b == "Raceband" else f"{b}{i}"
            print(f"{name:<12}{f:>6}{nf(f):>6}{nf(f):>#8x}" + "".join(f"{o:>+10.1f}" for o in off) + f"  {tag}")

if __name__ == "__main__":
    main()

# NACO — DJI Goggles 2 (analog FPV receive mod)

Analog FPV reception on a rooted **DJI Goggles 2** (`e3t_zv900`, firmware V01.14 / `10.00.81.97`), on
the goggles' own radio — no external hardware. **Receive only**; a power cycle restores stock.

![NACO analog FPV decoded on the DJI Goggles 2's own screen](g2/assets/naco-g2-demo.gif)

*Analog 5.8&nbsp;GHz FPV decoded and shown on the Goggles 2's own display — a clip from the built-in DVR.*

> **Private repo.** It holds the owner's own DJI radio images under `g2/install/images/` for disaster
> recovery only (kept out of shareable source tarballs by `.gitattributes`). DJI firmware and any
> HDZero reference spec are never redistributed. Use only on goggles you own.

## Documentation
- **Install (fork → flight):** [`g2/docs/G2-INSTALL.md`](g2/docs/G2-INSTALL.md)
- **Rooting & the V01.14 upgrade:** [`g2/docs/G2-ROOT-AND-UPGRADE.md`](g2/docs/G2-ROOT-AND-UPGRADE.md)
- **What an installer must do:** [`g2/docs/G2-INSTALLERS.md`](g2/docs/G2-INSTALLERS.md)
- **Browser (WebUSB) installer:** [`g2/docs/G2-WEB-INSTALLER.md`](g2/docs/G2-WEB-INSTALLER.md)
- **Findings / measurements:** [`g2/docs/G2-FINDINGS.md`](g2/docs/G2-FINDINGS.md)
- Project notes: [`g2/README.md`](g2/README.md)

## Quick install (your own goggles)
```sh
g2/install/install_g2.sh            # one command: build, push, hold gain -50s + sender levw, start
```
Or build the self-contained package (browser + adb installers):
```sh
g2/install/make_release.sh /path/to/android-ndk/.../llvm/prebuilt/<host>/bin
```

Or install from the browser (WebUSB) — **sign-in required**: <https://mediabox.nacofpv.com/vrx/g2>

Licensed GPL-3.0 (see [`LICENSE`](LICENSE)); third-party components keep their own licenses (`third_party/`, and each package's `LICENSES/`).

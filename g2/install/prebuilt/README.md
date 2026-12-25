# g2/install/prebuilt — device-side binaries that have no source in this repo

This folder holds prebuilt binaries the installers need but that are **not** rebuilt from
source here. Put them in this folder and commit them so a fresh clone is self-contained.

`.gitattributes` marks this folder `export-ignore`, so these binaries never enter the GPL
`source.tar.gz` that `make_release.sh` builds.

## pigeon_adb

The radio bridge used to talk to the Pigeon radio. It lives only on the goggles; there is no
source for it in this repo. Capture it once from **your own** goggles and commit it here:

```sh
# goggles connected over USB, adb root, NACO already installed on them:
adb pull /data/local/tmp/naco/pigeon_adb g2/install/prebuilt/pigeon_adb
chmod 755 g2/install/prebuilt/pigeon_adb
```

If NACO is not currently installed on the device, the runtime copy may be absent; pull it from
wherever you last staged it (e.g. `/data/local/tmp/pigeon_adb`), or stage it first.

Once it is here:
- `install_g2.sh` picks it up automatically (its `PIGEON_ADB` default is `g2/install/prebuilt/pigeon_adb`).
- `make_release.sh` uses it for the package `bin/pigeon_adb`.

**Provenance note:** before this binary goes into a *shareable* package (`make_release.sh`
with no flag), confirm it is yours / MIT-licensed. It is fine to keep here for your own private
backup and your own device either way.

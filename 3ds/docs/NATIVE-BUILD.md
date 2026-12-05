# Native 3DS build and package checks

The native engine builds from the committed `3ds/source`, `3ds/gfx` PNGs,
atlas descriptions and `3ds/romfs` data. A GameMaker `.build` directory is
not needed for rebuilding these assets and executables. The export tools
remain available when intentionally refreshing the original game data.

## Production and diagnostic profiles

```sh
export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM
export PATH="$DEVKITPRO/tools/bin:$DEVKITARM/bin:$PATH"
make -C 3ds
make -C 3ds EXTRA_CFLAGS='-DDOI_AUTOPLAY -DDOI_PERF_PROBE'
```

The first command uses `PROFILE=production`, objects in `3ds/build` and
executables in `3ds/doi3ds.*`. The second automatically uses the diagnostic
profile, storing both objects and executables in `3ds/build-diagnostic`.
Explicit diagnostic profiles can also be named with `PROFILE=display-probe`.
They do not overwrite the production executable.

Each object depends on `build-flags.json`. Its contents include the actual
compiler version and executable digest, C/C++/assembler/link options, profile and SDK-library
digests. The file's timestamp changes only when those inputs change, forcing
the affected objects to rebuild while preserving normal incremental builds.
Old objects are invalidated before the new fingerprint is recorded, including
on filesystems and make versions that compare timestamps at whole-second precision.
Changing options within the same profile therefore cannot reuse stale
objects. `make clean` cleans the selected profile, leaving shared assets
and executables belonging to other profiles in place.
Atlas headers and PNG dependency files live in the shared `3ds/build-gfx`
cache. Switching code profiles therefore reuses the already converted
textures. Changes to atlas descriptions or their PNG inputs rebuild them.

Atlas paths are relative to their `.t3s` files. Validate them with:

```sh
python3 3ds/tools/atlas_paths.py
```

This rejects absolute paths, references outside `gfx` and missing images.
The sprite/front exporters emit the same relative form.

## One release command

Install the exact host dependencies from `3ds/requirements-native.txt`
in a virtual environment. Supply an existing makerom 0.19 executable, or
explicitly request its download with `--fetch-makerom`. The latter verifies
the SHA-256 of the official platform archive before extracting its one
executable; it does not install system software.

```sh
python3 3ds/tools/native_release.py \
  --version 61 --title-version 13 \
  --output /absolute/path/to/fidelite-v61 \
  --makerom /absolute/path/to/makerom \
  --update-root
```

By default this runs the native host tests, validates atlas paths, builds
production and creates CIA, 3DSX, SMDH, ELF, source archive, FBI QR and
SHA-256 sums. `--clean` also discards the production objects first.
`--skip-tests` is reserved for a run where the exact sources have already
passed the native suite separately. `--package-only` uses a current,
fingerprinted production build and still verifies its freshness.

Checks inspect the actual package headers and contents: same title ID,
requested TMD version, complete embedded RomFS, icon/3D metadata, startup
stack, per-function stack reports, production compiler flags and absence
of known diagnostic markers. The QR is decoded and compared to its exact
tag-pinned CIA URL. A failed command or check stops packaging. The script
never commits, tags, pushes, or publishes. `--update-root` copies only the
verified downloads/QR into the repository root for subsequent review and
publication.

`verification.json` records the build fingerprint and the source commit
observed during the run. When packaging uncommitted changes, that commit
alone is not a complete source identity; the source archive and its hash
remain part of the output.

## Native CI

`.github/workflows/native-3ds.yml` runs for `3DS-port`, `3ds-v*`, native PR
changes and manual dispatch. The host job runs `3ds/tests`. The ARM job
uses the official devkitPro 20260610 image pinned by immutable digest,
cleans the production build and rebuilds the atlases from the local images.
It then packages and verifies CIA/3DSX/QR with the same release command.
The host requirements, actions and downloaded makerom archive are pinned.

The version/TMD pair is explicit in `3ds/release.json`; tag runs check that
the tag agrees. CI artifacts are verification outputs, not an automatic
GitHub release. These checks do not replace execution on a physical Old
3DS, especially for memory pressure, stereoscopy and timing.

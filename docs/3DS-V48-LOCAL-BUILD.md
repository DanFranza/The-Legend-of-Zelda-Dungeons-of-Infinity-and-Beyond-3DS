# Build local v48

La version v48 est construite localement sur macOS, sans GitHub Actions.

Outils utilisés :

- devkitPro/devkitARM pour le binaire 3DS ;
- `3dsxtool` pour le `.3dsx` ;
- `makerom` pour le `.cia` ;
- `mkromfs3ds` et le RomFS du projet.

Artefacts validés localement :

- `doi3ds.3dsx`
- `doi3ds.cia`
- `doi3ds.smdh`

SHA-256 du CIA v48 : `8d355a9148f8e12343368c8b5a1ef4bb1c5ee8e949f2ef7538ac3d7d113f380f`

# Enabled drivers and features by build

[Download the latest stable catalogue](https://github.com/openshwprojects/OpenBK7231T_App/releases/latest/download/enabledFeatures.md)

For a specific version, open its GitHub release and look for `enabledFeatures.md`. For a branch or pull request, open the **Merge Artifacts** job summary or download the combined build artifact. Older releases may predate the catalogue.

- **Features** compares common options across builds. DHT is a built-in capability handled outside the driver table.
- **Drivers by build** lists the names accepted by `startDriver` for each platform and variant.
- **Builds by driver** shows where to find a particular driver.
- **Packaged files** maps firmware filenames to the corresponding build, including alternate image names.

Each row represents one firmware matrix entry. Simulator builds are excluded. Multiple packaging formats of the same application share a row. Compiled support does not establish that a driver is running, that its pins are configured or that the hardware is present.

## How it works

In a disposable CI checkout, `scripts/enabled_features.py prepare` adds temporary preprocessor markers beside the entries in `g_drivers` in `src/driver/drv_main.c`. The firmware compiler reports the selected names and feature flags together. No platform definitions or variant numbers are reproduced in the generator.

The build saves a small JSON manifest with its firmware. The merge job checks the manifests against the workflow matrix and packaged files before publishing the catalogue. If a record is missing, ambiguous or incomplete, inspect the catalogue steps in the build and merge logs. CI omits the catalogue and can still distribute the firmware.

## Local checks

From the repository root with Python 3, PyYAML and GCC installed, run:

```sh
python3 -m unittest discover -s scripts -p test_enabled_features.py
```

Set `CC` to a GCC executable to use a cross-compiler. To regenerate from an existing run, unpack the individual firmware artifacts together into one directory and use the matching source revision:

```sh
python3 scripts/enabled_features.py render <directory> <version> <commit>
```

The command writes `enabledFeatures.md` in that directory. Only run `prepare` in a disposable checkout because it edits the driver source in place.

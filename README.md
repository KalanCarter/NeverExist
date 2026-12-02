# NeverExist for Geode

NeverExist targets Geode SDK 6.0.0 and Geometry Dash 2.2091 on Windows x64. The mod checks the executable against the SHA-256 recorded in `native/Core.hpp` before it installs the hooks. It uses Geode-managed hooks at the audited addresses and shares the original native Smart Template implementation.

## Install and build

Place `neverexist.smart-template.geode` in the game's `geode/mods` directory and start Geometry Dash with Geode 6.0.0. Use the standard Geode launch and disable the old NeverExist injector to avoid loading the same hooks twice.

Keep the NeverExist/MaybeExist versions of the three `GJ_GameSheet02` PNGs in the game's `Resources` directory. The in-editor sprites and Browser previews use the game's existing sprite batch, so both marker images must be present in that atlas. This release includes all six standalone PNGs for reference and verifies the installed atlas with `python tools/atlas_assets.py`. Installation does not edit game assets.

To rebuild, use an x64 Visual Studio Developer Command Prompt with CMake 3.29+, Ninja, Git, and Geode CLI 4.0.1+ available. Set `GEODE_SDK` to your v6.0.0 SDK checkout. `BUILD_GEODE.bat` uses the `bindings` checkout beside `CMakeLists.txt` when no override is set. Set `GEODE_BINDINGS_REPO_PATH` to use a different local checkout. The source archive includes project code and requires the SDK and its bindings separately. The tested SDK revision is `fcbf84c15a18924df29c01636d46450f935c220c` and the tested bindings revision is `350b544555721063fee9363a3675fc453dfcbb0e`.

```bat
set "GEODE_SDK=C:\path\to\geode-sdk"
set "GEODE_BINDINGS_REPO_PATH=C:\path\to\NeverExist\bindings"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DGEODE_DONT_INSTALL_MODS=ON -DCMAKE_SUPPRESS_REGENERATION=ON
cmake --build build
```

Run the commands again over the same build directory for incremental builds. The built package is `build/neverexist.smart-template.geode`.

## Smart Templates and level transport

- The Template Only control cycles MustExist, NeverExist, and MaybeExist. Smart Templates retain the original all-empty negative constraints, wildcard matching, transformations, and Browser previews.
- Old local marker states stored in property 157 remain readable. Level save and autosave encode the two special states as ordinary Reference Only markers with reserved group tags and a `NECLOUD1` text header. The editor restores the original states before loading the objects and removes the transport data from the working copy. The separate Smart Template Browser library remains local.
- `GDST_Runtime.log` is in Geode's save directory under `mods/neverexist.smart-template`. A working startup records all sixteen hooks. Save and reopen a disposable level to look for `[CLOUD ENCODE]` and `[CLOUD DECODE]`.

See `NATIVE_README.md` for the format, the fallback behavior in vanilla, and the boundaries of the encoding. Files under `verification` describe the native build and its historical tests.

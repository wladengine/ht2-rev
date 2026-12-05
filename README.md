# Hard Truck 2 — modernization 0.1.0

Windows x86 source release based on Steam 8.1 branch `baseline`. See the [release notes](docs/RELEASE_NOTES.md).

## SDL3 build and launch

Follow the prerequisites below. Set `$game` to your installation and `$sdk` to the SDL3 Visual C++ SDK root (tested with 3.2.28).

```powershell
./tools/build-windows.ps1 -GameExe "$game/king.exe" -Sdl3Sdk $sdk
```

Create a separate writable copy of the game including its compatibility wrapper. In that copy only, install `.local/build-sdl/king-drive.exe` as `king.exe` alongside the built x86 `SDL3.dll`. Set `$copy` to that directory and run `python tools/launcher.pyw "$copy"`. Keep original files and saves untouched. The optional hybrid build uses `-VulkanRoad`, the separate x86 plugin in `tools/vulkan-road`, patched D2GI and DXVK. Full native Vulkan is planned for 0.2.0.

## Optional resources

Stock Load and Save panels work without custom artwork. To generate wider plates, install Pillow and NumPy, supply your own authorized 322 × 460 cover image and an empty output directory.

```powershell
python tools/build_save_panels.py "$copy/COMMON" "$cover" "$output"
```

Back up the staged archives before installing the generated `esc15.RES` and `esc16.RES` in the copy's COMMON directory. Restore both backups to revert. These archives contain original artwork. Keep them private. The same applies to generated font and panel packs. See `python tools/make-lcd-fonts.py --help` for local font generation. Fonts, cover images, game data, saves and recordings are excluded from this release.

## Build on Windows

Install Git, PowerShell 7, Python 3.12, the MSVC v142 x86/x64 component (14.29.30133) and Windows SDK 10.0.26100.0, including the x86 libraries. Use a legally obtained installation of the game. From PowerShell in this checkout:

```powershell
python -m venv .venv
.\.venv\Scripts\python -m pip install -r requirements-dev.txt
$env:PATH = "$PWD\.venv\Scripts;$env:PATH"
$game = Read-Host 'Game directory'
.\dev.cmd doctor
.\dev.cmd check -GameExe "$game\king.exe"
.\dev.cmd run -GameDir "$game"
```

`doctor` prints the resolved tools. `check` builds the game and runs the native sound regression. `build` builds just the game. For a nonstandard installation, set `VCToolsInstallDir` and `WindowsSdkDir` or pass `-VcDir` and `-SdkRoot`. The launcher sets execution policy for its own process. Each build uses an explicit resource donor and records its SHA-256, toolchain, build options and Git revision in a private manifest.

`run` launches a fresh game copy and records its exit status. Use `prepare` to stage the copy for a debugger and set its working directory to the printed path. The user installation and profiles are only read as allowed inputs. The launcher excludes existing profiles when copying resources.

## Verify and contribute

```powershell
.\dev.cmd test -GameExe "$game\king.exe"
```

Use the Russian Steam 8.1 EXE (SHA-256 `31fbd1dbbe7706183f09a3688482791255db2bfb557c02675374b96796ce2ebd`) with its game resources for comparisons. The baseline reference build has normalized SHA-256 `5e3a9d46416b3584fb6195d338e33a5d0e495ea6ba7a646aa629b08b7920cd2a`. Run `python tools/compare-builds.py FIRST.exe SECOND.exe` to compare builds while masking only PE timestamps and checksum. See the [test catalog](docs/REGRESSIONS.md) for coverage, negative controls and private-input scenarios.

| Path | What belongs there |
|---|---|
| `src/`, `symbols.csv`, `units.csv` | Game source and original address/unit mappings |
| `tools/` | Reusable build, run preparation and binary comparison tools |
| `tests/` | Regression code, synthetic inputs, expected behavior and analyzers for user-supplied data |
| `.local/build/`, `.local/logs/` | Executables, objects, linker maps, resource provenance and build manifests |
| `.local/fixtures/` | Local copies of game inputs, saves and private reproduction materials |
| `.local/runs/`, `.local/regressions/` | Disposable game copies, captures, dumps and test results |

Commit source and reproducible tests. Keep original executables, reference machine code, private profiles, recorded telemetry, videos and reports outside Git. When reporting a defect, give the smallest reproducer, relevant hashes and observed behavior. [Regression report template](.github/ISSUE_TEMPLATE/gameplay-regression.md)

## Storage for finished runs

Passing SDL driving, tanker and world-event tests archive large identical resources from their disposable copies. The manual playtest keeps its full game directory. To make an archived run playable again, use the path of the directory containing `archived-game-assets.json`.

```powershell
python tools/run_assets.py restore "archived-run"
```

The manifest records each removed file's name, SHA-256, length and modification time. The private store holds an independent copy of each distinct asset. Restoration checks the hashes, creates ordinary files and stops if a destination already contains different bytes. Move the store with the archives or pass its new directory using `--store`.

To retire a finished copy explicitly, run the following command from the checkout.

```powershell
python tools/run_assets.py archive "finished-run" --donor "complete-game-copy" --store ".local/asset-store/steam81"
```

The archiver considers selected static game formats of 32 KiB or larger. Executables, maps, private saves, configuration, traces and modified assets remain in the run. Reproducing a historical executable can require uncommitted recorder patches, the exact compiler and the original resource donor. A source commit alone also cannot reproduce a personal save or a recorded encounter.

## Portable save reader

Build the headless chunk lister with CMake on Windows or Linux. The Windows extractor reads an individual campaign slot from a copied profile.

## SDL3 window and input

Run the optional SDL3 host to exercise keyboard and controller input, focus, resize and shutdown.

The optional Windows x86 game build uses SDL input to drive the player’s vehicle.

## Game ownership

This unofficial fan project is independent of SoftLab-NSK and Fulqrum Publishing. Building needs resources from your own original executable. Playing needs the installed game assets. The game is available on [Steam](https://store.steampowered.com/app/4487840/), [GOG](https://www.gog.com/game/hard_truck_2_king_of_the_road) and ZOOM Platform. Rights holders can contact the project through its issue tracker.

### Windows playtest settings

Run `python tools/launcher.pyw "<staged game directory>"` with Python 3 and Tk, or open `settings.cmd` in the prepared SDL night-lighting playtest. The launcher edits that copy's TRUCK.INI and starts the game in its own directory. Separate settings cover gradual freight recruitment, model-dependent rival acceleration, night lighting, world and vehicle LOD, map smoothing and panel fonts. Save and restart to apply changes.

[Windows SDL3 release notes](docs/RELEASE_NOTES.md)

In a staged copy with the [D2GI playfield patch](tools/d2gi-playfield.patch), the Display tab offers eight render sizes and a borderless fullscreen mode. At 2560×1440 on a QHD desktop the game renders a 1920×1440 field with 320-pixel side bars. The desktop display mode stays in place. The selected game and wrapper settings apply at startup.

### Cleaning reviewed regression copies

`tools/clean_regressions.py` archives selected staged game directories under `.local/regressions`; it does not guess whether old runs passed or search for copies to delete. Run it only after the selected processes have exited. First preview, then either run a relevant regression check as the gate or record that the old issue has been investigated and resolved:

```powershell
python tools/clean_regressions.py --run .local/regressions/example/game --donor "$game"
python tools/clean_regressions.py --run .local/regressions/example/game --donor "$game" --apply --check python tests/example_check.py
python tools/clean_regressions.py --run .local/regressions/example/game --donor "$game" --apply --resolved "Issue investigated and fixed"
```

Repeat `--run` for multiple game copies. Put `--check` last: all following arguments form the command. A nonzero exit leaves every selected copy untouched. A zero exit only proves what the supplied command checks, so select a check relevant to those exact runs. `--resolved` is an explicit human review, not an automatic success determination. Existing runners already archive passing SDL driving, tanker and world-event copies; skipped, failed or unclear results should remain until reviewed. The tool uses the archive and restore mechanism above; it retains reports, saves, executable files, diagnostics and resources that differ from the donor. An archived run needs restoration before reuse.

## Private regression inputs

For optional replay checks set trusted SHA-256 values locally. Use HT2_TEST_PROFILE_SHA256 for respawn and SDL drive, HT2_TEST_XAI_SHA256 and HT2_TEST_LISTING_SHA256 for the extracted slot and listing, HT2_TEST_HIRE_SHA256 for first hire, and HT2_TEST_VIDEO_SHA256 and HT2_TEST_TRACE_SHA256 for the Bukhta night route. Missing or mismatched values fail the corresponding private check. Ordinary builds and portable tests need none of these inputs.

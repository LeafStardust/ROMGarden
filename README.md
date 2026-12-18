# ROMGarden

A customizable ROM launcher and collection manager with embedded emulation, themed title screens and standalone launch support.

**Development status** • The first Windows prototype lists Dark Rising chapters and checks for local files. It cannot play games yet. No game files are included.

## Try the collection checker

1. Open [Windows builds](https://github.com/LeafStardust/ROMGarden/actions/workflows/windows.yml) and select a successful run while signed in.
2. Download the ROMGarden-Windows-x64 artifact and extract the entire ZIP.
3. Run ROMGarden.exe. Missing files are expected on first launch.
4. Optionally place your own files in `collections/dark-rising/ROMs/` beside [the manifest](collections/dark-rising/collection.json). Use the filenames shown by the checker. It checks file presence only.

Kaizo is an alternative to the first chapter. Each game will have an independent save. Keep ROMs, saves and personal settings out of commits and issue attachments.

## Build locally

Use CMake 3.24+, Git and Visual Studio 2022 C++ build tools on Windows x64. Configuration downloads nlohmann/json.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix dist
.\dist\ROMGarden.exe
```

## Roadmap

- Run one GBA game with embedded mGBA and verify save persistence.
- Build the Dark Rising title screen, Continue and Chapter Select. Return to the menu in the same window.
- Add the expandable library and direct launch into a chosen collection.
- Evaluate DS and 3DS support separately.

Licensing is undecided. No public release has been published.

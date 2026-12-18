# ROMGarden

A strictly offline ROM library and player for Windows. Launch games directly with their own window, controls and save profiles.

[Architecture, visual direction and version workflow](ARCHITECTURE.md)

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

## Development

Dark Rising Combined is a separate project. The existing checker predates that decision. The first development target is a standalone game player using the mGBA Libretro core.

Use a dedicated `version/vX.Y.Z` branch for every version, including patches. See the [milestones](ARCHITECTURE.md#proposed-milestones) for planned builds.

Licensing is undecided. No public release has been published.

# XYZ Web Pick

A zero-freeze, native **C++20 / Qt6** Windows URL router, browser picker, and clipboard link launcher built on the **XYZ-Project v4.0** portable architecture.

<p align="center">
  <img src="assets/showcase_hero.png" alt="XYZ Web Pick Showcase — Instant Link Picker and App Manager" width="100%" />
</p>

Unlike `.NET`/WPF browser pickers that cold-start on every click or hang on blocking URL lookups, **XYZ Web Pick** runs a lightweight warm tray daemon backed by overlapped Win32 Named Pipe IPC (`\\.\pipe\XYZ_WebPick_IPC_v1`) and performs all URL cleaning purely locally in microseconds.

## Showcase

| Instant Link Picker Popup | Apps, Domain Rules & System Manager |
| :---: | :---: |
| ![XYZ Web Pick Link Picker](assets/showcase_picker.png) | ![XYZ Web Pick Manager](assets/showcase_manager.png) |

## Highlights

- **Zero-Freeze Instant Popup**: Warm daemon + static zero-dependency Win32 launcher (`XYZ-Web-Pick.exe` and CLI alias `xyzpick.exe`) delivers instant pick popups without blocking network calls.
- **Any App, Not Just Browsers**: Add any browser (installed or portable), media player (`PotPlayer`, `VLC`), downloader (`JDownloader`, `yt-dlp`), or custom `.exe`/`.bat`/`.cmd`/`.lnk` via Browse or drag-and-drop. Supports `{url}` argument templates and Private/Incognito quick launch (`Shift+Click` or `Shift+1..9`).
- **Pick Copied Links From Anywhere**: Copy any link or plain-text URL from any app, game, or chat and press **`Alt+Shift+L`** (configurable) or run `xyzpick --clip` to open the picker immediately.
- **1-Click Copy & Local Tracker Cleaner**: Copy links with retry-safe Win32 Unicode clipboard handling (`C` key), strip tracking parameters (`utm_*`, `fbclid`, `gclid`, `si`, etc.), and unwrap Outlook SafeLinks / Google redirects locally.
- **Domain Routing Rules**: Auto-route specific hosts, substrings, prefixes, or regex patterns to a chosen app (hold `Shift` on click to bypass rules and force the picker).
- **Windows Integration Built In**:
  - Official Windows browser registration (`HKLM`/`HKCU` `StartMenuInternet` + `RegisteredApplications`)
  - 1-click PC `PATH` injection (`xyzpick` / `XYZ-Web-Pick`)
  - Silent `--tray` Windows startup toggle
  - Auto-scan installed browsers & auto-migrate legacy BrowserPicker settings on first run
- **XYZ Anime Dark Glass UI (DeepGlow-Safe)**: Frameless smoked-glass interface with `AUTO (BG Chameleon)` wallpaper palette extraction + 10 built-in `GLICKKO_DARK_PALETTE` seeds.

## Releases

Download from the [Releases](../../releases) page:

- **`XYZ-Web-Pick-v1.0.0-Windows-x64-Setup.exe`** — Standard Windows installer wizard (optional Browser Registration, `PATH` injection, Start Menu/Desktop shortcuts, `--tray` autostart, and full uninstaller).
- **`XYZ-Web-Pick-v1.0.0-Windows-x64-Portable.zip`** — Standalone zero-dependency portable package. Extract anywhere and run `XYZ-Web-Pick.exe` (all config stays inside `_internal/Data/config.json`).

## Keyboard Shortcuts & CLI

### Inside Picker Popup
| Key | Action |
| :--- | :--- |
| `1` – `9` | Launch corresponding app immediately |
| `Shift + 1` – `9` | Launch app in Private / Incognito mode |
| `Up` / `Down` + `Enter` | Navigate and open selected app |
| `C` | Copy current URL to clipboard and close |
| `Esc` | Dismiss picker |

### Global & CLI (`PATH`)
```powershell
xyzpick https://example.com   # Open picker for a URL
xyzpick --clip                # Open picker with URL currently in clipboard
xyzpick --manage              # Open Apps, Domain Rules & System Manager
xyzpick --tray                # Start warm daemon silently in system tray
```
- Global hotkey (default): **`Alt+Shift+L`** — capture URL from clipboard and pop up the picker anywhere.

## Building From Source (Windows / MSYS2 UCRT64)

Requirements: MSYS2 UCRT64 (`mingw-w64-ucrt-x86_64-gcc`, `mingw-w64-ucrt-x86_64-cmake`, `mingw-w64-ucrt-x86_64-ninja`, `mingw-w64-ucrt-x86_64-qt6-base`).

```powershell
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The assembled portable output is generated at `build/Release_Ready/` with `XYZ-Web-Pick.exe`, `xyzpick.exe`, and `_internal/`.

To build the Windows Setup installer (requires Inno Setup 6):
```powershell
iscc installer\XYZ-Web-Pick.iss
```

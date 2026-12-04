# VayuPDF
Experimental Win32 and PDFium reader for Windows. Phase 1 is in development.

Use File → Open, drop local files on the window, or pass paths on the command line. Ctrl+Tab cycles through documents. Page Up and Page Down change pages. The View menu provides fit and zoom controls. Ctrl+G jumps to a page. Ctrl+P opens the Windows print dialog with range selection. Protected files prompt for a password.

## Build
In a Visual Studio 2022 C++ development shell with CMake and Python installed:

```powershell
./scripts/dependency.ps1 -Arch x64
python scripts/fixture.py tests/sample.pdf
cmake -S . -B build -A x64 "-DCMAKE_PREFIX_PATH=$pwd/deps/pdfium"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
./build/Release/VayuPDF.exe tests/sample.pdf
```

Use arm64 for the dependency and ARM64 for CMake for native Windows on Arm. The Windows workflow packages the release build as an unsigned portable directory ZIP and a per-user installer.

## Current limitations
Opening, interactive selection, thumbnails and printing currently use the UI process. Use trusted test documents during development. The app opens files read-only and does not execute document actions. The classic PDFium Windows file-access API has a 32-bit unsigned file length; the adapter rejects lengths above 4,294,967,295 bytes before narrowing. Visible page regions are rendered into 256-pixel tiles with a shared bounded LRU cache. PDFium's own memory consumption is separate.

Two-page spreads, optional Direct2D composition, preview tiles, progressive cancellation and worker-based search are available for local documents. Performance and compatibility targets await measurements. The generated sparse files exercise offset handling and are unsuitable for benchmarking scan decoding.

The current preview also supports mouse-wheel continuous scrolling, page rotation, full screen, current-page-first text search, match outlines, mouse text selection and copying. Screen rendering uses a separate tile process. Synthetic tests check known foreground and background pixels.

Reading positions, recent files, cache choice and optional session restoration are stored under the Windows user's Local App Data directory. The portable ZIP includes a portable.flag marker to use an adjacent settings file. User-interface measurements are reported in window.json and the captured window is included as window.png when the runner supports capture.

## Installation
Download the artifact for your Windows architecture from a successful Windows workflow run. Extract the outer GitHub artifact ZIP. Run the Setup executable for a per-user installation, or unpack the inner Portable ZIP and run VayuPDF.exe beside pdfium.dll. The default-app choice stays with Windows Settings.

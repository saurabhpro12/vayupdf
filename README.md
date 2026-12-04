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
Opening, text extraction, thumbnails, printing and encrypted document rendering currently use the UI process. Use trusted test documents during development. The app opens files read-only and does not execute document actions. The classic PDFium Windows file-access API has a 32-bit unsigned file length; the adapter rejects lengths above 4,294,967,295 bytes before narrowing. Visible page regions are rendered into 256-pixel tiles with a shared bounded LRU cache. PDFium's own memory consumption is separate.

Double-page layout, accelerated composition, fully asynchronous search and progressive decoding remain open. Performance and compatibility targets await measurements. The generated sparse files exercise offset handling and are unsuitable for benchmarking scan decoding.

The current preview also supports mouse-wheel continuous scrolling, page rotation, full screen, current-page-first text search, match outlines, mouse text selection and copying. Unencrypted screen rendering uses a separate tile process. The font-independent synthetic test hashes no screenshots; it checks known foreground and background pixels in PDFium output.

Reading positions, recent files, cache choice and optional session restoration are stored under the Windows user's Local App Data directory. The portable ZIP includes a portable.flag marker to use an adjacent settings file. User-interface measurements are reported in window.json and the captured window is included as window.png when the runner supports capture.

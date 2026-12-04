# Measurement method
CI generates a 445-byte single-page PDF containing a black square on white paper. A pixel test checks both colours. Larger fixtures repeat the page dictionary 10,000 times and insert a sparse stream before the xref table. The last-page pixel check tests the actual PDFium adapter at offsets above 2 GiB. It does not measure the decode cost of a scanned book.

Run benchmarks/window.ps1 with -Exe, -Pdf and -Output on Windows. The timer ends when the window title exposes a page count. It measures neither a guaranteed cold start nor the instant at which every visible tile appears. The process sample currently covers the UI process. Child memory and total system cache can be material. Compare readers on the same local disk, Windows build, display scaling, document, power plan and hardware. Record first-paint and frame timings separately. Cold-start, sustained scrolling FPS and competitor results are pending.

Use scripts/fixture.py with --pages 10000 and --padding-mib 100, 500, 1024 or 2048 to reproduce size and offset cases. The Windows workflow stores measurement JSON, captured window, portable ZIP, installer and checksums together.

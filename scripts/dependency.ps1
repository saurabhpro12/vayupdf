param([ValidateSet('x64','arm64')][string]$Arch='x64')
$ErrorActionPreference='Stop'
$release=Invoke-RestMethod 'https://api.github.com/repos/bblanchon/pdfium-binaries/releases/tags/chromium%2F8193'
$asset=$release.assets | Where-Object name -eq "pdfium-win-$Arch.tgz"
if ($asset.digest -notmatch '^sha256:[a-f0-9]{64}$') { throw 'Missing published SHA-256' }
Invoke-WebRequest $asset.browser_download_url -OutFile pdfium.tgz
if ("sha256:$((Get-FileHash pdfium.tgz).Hash)" -ne $asset.digest) { throw 'PDFium digest mismatch' }
New-Item -ItemType Directory -Force deps/pdfium | Out-Null
tar -xf pdfium.tgz -C deps/pdfium
if ($LASTEXITCODE) { throw 'PDFium extraction failed' }

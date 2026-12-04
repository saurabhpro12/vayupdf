param([ValidateSet('x64','arm64')][string]$Arch='x64')
$ErrorActionPreference='Stop'
$hashes=@{
    x64='7af887b8d1644395b5b2f536c67e58c8901e6cd5d3ae78b6d1aa94e6cb92017f'
    arm64='dc7a249524db527c22bf31158e9ff02374396ed2da6783d85dae7073e92d198e'
}
Invoke-WebRequest -MaximumRetryCount 3 "https://github.com/bblanchon/pdfium-binaries/releases/download/chromium%2F8193/pdfium-win-$Arch.tgz" -OutFile pdfium.tgz
if ((Get-FileHash pdfium.tgz).Hash -ne $hashes[$Arch]) {throw 'PDFium digest mismatch'}
New-Item -ItemType Directory -Force deps/pdfium | Out-Null
tar -xf pdfium.tgz -C deps/pdfium
if ($LASTEXITCODE) {throw 'PDFium extraction failed'}

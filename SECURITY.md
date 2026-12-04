# Security
This development build parses documents in-process. A PDFium defect can affect the reader and expose the current user's privileges. A viewport bitmap limit does not limit PDFium's total allocations. There is no security review or sandbox certification.

For dependency updates, select an upstream non-V8 release, review PDFium and Chromium security fixes and component notices, update the release tag, and rebuild and run native rendering tests on both architectures. The downloader compares each archive with the release asset digest returned by GitHub; compromise of the publisher or release account remains in scope.

Report a suspected vulnerability privately through GitHub's repository security reporting feature when enabled. Avoid attaching private PDFs to public issues.

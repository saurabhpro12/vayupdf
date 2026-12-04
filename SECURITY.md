# Security
This development build parses documents in-process. A PDFium defect can affect the reader and expose the current user's privileges. A viewport bitmap limit does not limit PDFium's total allocations. There is no security review or sandbox certification.

For dependency updates, select an upstream non-V8 release, review PDFium and Chromium security fixes and component notices, update the release tag, and rebuild and run native rendering tests on both architectures. The downloader compares each archive with its reviewed SHA-256 digest stored in the source tree; compromise of the publisher or release account remains in scope.

Report a suspected vulnerability privately through GitHub's repository security reporting feature when enabled. Avoid attaching private PDFs to public issues.

The tile renderer for unencrypted files now uses a child process. The parent passes four explicitly listed handles for a read-only file, a fixed-size shared tile and two events. The child can return one 256 × 256 tile at a time. A Windows job limits the child to one process and 512 MiB of committed process memory and terminates it on job closure. A crashed worker gets one restart. Before resuming the child, the parent sets low integrity and disables token privileges. Launch fails closed if these operations fail. Filesystem and network access are not confined. Document opening, geometry, selection, thumbnails and printing still use PDFium in the UI process.

Encrypted files now send the supplied password to the rendering child in an inherited anonymous shared memory section only during document opening. Both sides erase the bootstrap field after use or shutdown. A protected file whose child crashes must be reopened to supply the password again. The password never enters the command line, configuration or logs.

"""Generate a PDF with a black central square and optional sparse padding."""
import argparse
from pathlib import Path

def generate(path, pages, padding):
    contents = b"16 16 32 32 re f\n"
    with path.open("wb") as out:
        out.write(b"%PDF-1.7\n")
        offsets = [0]
        def obj(data):
            offsets.append(out.tell())
            out.write(f"{len(offsets)-1} 0 obj\n".encode() + data + b"\nendobj\n")
        obj(b"<< /Type /Catalog /Pages 2 0 R >>")
        kids = " ".join(f"{i+4} 0 R" for i in range(pages))
        obj(f"<< /Type /Pages /Count {pages} /Kids [{kids}] >>".encode())
        obj(f"<< /Length {len(contents)} >>\nstream\n".encode()+contents+b"endstream")
        for _ in range(pages):
            obj(b"<< /Type /Page /Parent 2 0 R /Resources <<>> /MediaBox [0 0 64 64] /Contents 3 0 R >>")
        if padding:
            offsets.append(out.tell())
            out.write(f"{len(offsets)-1} 0 obj\n<< /Length {padding} >>\nstream\n".encode())
            out.seek(padding, 1)
            out.write(b"\nendstream\nendobj\n")
        xref = out.tell()
        out.write(f"xref\n0 {len(offsets)}\n0000000000 65535 f \n".encode())
        for offset in offsets[1:]:
            out.write(f"{offset:010d} 00000 n \n".encode())
        out.write(f"trailer\n<< /Root 1 0 R /Size {len(offsets)} >>\nstartxref\n{xref}\n%%EOF\n".encode())

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("path", type=Path)
    p.add_argument("--pages", type=int, default=1)
    p.add_argument("--padding-mib", type=int, default=0)
    args = p.parse_args()
    if args.pages < 1 or not 0 <= args.padding_mib <= 8192:
        p.error("Specify a positive page count and 0–8192 MiB padding")
    generate(args.path, args.pages, args.padding_mib << 20)

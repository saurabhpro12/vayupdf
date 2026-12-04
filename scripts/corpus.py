"""Small deterministic PDFium integration fixtures, all content generated locally."""
import argparse
import hashlib
import struct
import zlib
from pathlib import Path

def write(path, objects, trailer=b""):
    with path.open("wb") as f:
        f.write(b"%PDF-1.4\n")
        offsets = [0]
        for number, obj in enumerate(objects, 1):
            offsets.append(f.tell())
            f.write(f"{number} 0 obj\n".encode()+obj+b"\nendobj\n")
        xref = f.tell()
        f.write(f"xref\n0 {len(offsets)}\n0000000000 65535 f \n".encode())
        for offset in offsets[1:]:
            f.write(f"{offset:010d} 00000 n \n".encode())
        f.write(f"trailer\n<< /Size {len(offsets)} /Root 1 0 R ".encode()+trailer+
                f" >>\nstartxref\n{xref}\n%%EOF\n".encode())

def stream(data, attrs=b""):
    return b"<< /Length "+str(len(data)).encode()+b" "+attrs+b" >>\nstream\n"+data+b"\nendstream"

def rc4(key, data):
    table = list(range(256))
    j = 0
    for i in range(256):
        j = (j + table[i] + key[i % len(key)]) % 256
        table[i], table[j] = table[j], table[i]
    i = j = 0
    out = bytearray()
    for c in data:
        i = (i+1) % 256
        j = (j+table[i]) % 256
        table[i], table[j] = table[j], table[i]
        out.append(c ^ table[(table[i]+table[j]) % 256])
    return bytes(out)

def generate(dest):
    dest.mkdir(parents=True,exist_ok=True)
    catalog = b"<< /Type /Catalog /Pages 2 0 R >>"
    pages = b"<< /Type /Pages /Count 1 /Kids [3 0 R] >>"
    def page(resources, box=b"256 256"):
        return b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 "+box+b"] /Contents 4 0 R /Resources "+resources+b" >>"
    font=b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"
    text=b"BT /F 12 Tf 12 160 Td (VayuPDF test Test) Tj ET"
    base=[catalog,pages,page(b"<< /Font << /F 5 0 R >> >>"),stream(text),font]
    write(dest/"text.pdf",base)
    # Legacy standard encryption is exercised only as a reader compatibility fixture.
    pad=bytes.fromhex("28bf4e5e4e758a4164004e56fffa01082e2e00b6d0683e802f0ca9fe6453697a")
    md5=lambda value:hashlib.md5(value,usedforsecurity=False).digest()
    ident=md5(b"VayuPDF deterministic test document")
    padded=lambda password:(password+pad)[:32]
    owner=rc4(md5(padded(b"fixture-owner"))[:5],padded(b"reader"))
    key=md5(padded(b"reader")+owner+struct.pack("<i",-4)+ident)[:5]
    user=rc4(key,pad)
    objkey=md5(key+b"\x04\x00\x00\x00\x00")[:10]
    encrypted=list(base)
    encrypted[3]=stream(rc4(objkey,text))
    encrypted.append(f"<< /Filter /Standard /V 1 /R 2 /O <{owner.hex()}> /U <{user.hex()}> /P -4 >>".encode())
    write(dest/"protected.pdf",encrypted,f"/Encrypt 6 0 R /ID [<{ident.hex()}> <{ident.hex()}>]".encode())
    write(dest/"mixed.pdf",[catalog,b"<< /Type /Pages /Count 2 /Kids [3 0 R 6 0 R] >>",
          base[2],base[3],font,page(b"<< /Font << /F 5 0 R >> >>",b"400 200")])
    image=bytes((x//8+y//8)%2*255 for y in range(256) for x in range(256))
    write(dest/"scan.pdf",[catalog,pages,page(b"<< /XObject << /Scan 5 0 R >> >>"),
         stream(b"q 256 0 0 256 0 0 cm /Scan Do Q"),stream(zlib.compress(image),
         b"/Type /XObject /Subtype /Image /Width 256 /Height 256 /ColorSpace /DeviceGray /BitsPerComponent 8 /Filter /FlateDecode")])
    drawing=b"0.1 w\n"+b"".join(f"0 {i} m 20000 {8191-i} l S\n".encode() for i in range(8192))
    write(dest/"drawing.pdf",[catalog,pages,page(b"<<>>",b"20000 12000"),stream(drawing)])
    (dest/"empty.pdf").write_bytes(b"")
    (dest/"invalid.pdf").write_bytes(b"an ordinary text file")
    (dest/"truncated.pdf").write_bytes(b"%PDF-1.7\n1 0 obj\n<< /Type")

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("directory",type=Path)
    generate(parser.parse_args().directory)

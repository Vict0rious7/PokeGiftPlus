#!/usr/bin/env python3
"""Write Test/Vectors/zip.json: small zips (deflated, stored, folders, macOS metadata) holding synthetic events
from formats.json, to test the app's own zip reader. Usage: python3 -I Tools/zip_vector.py Test/Vectors/formats.json"""

import io
import json
import sys
import zipfile

files = {f["ref"]: f for f in json.load(open(sys.argv[1]))["files"]}
mew = bytes.fromhex(files["g4_pcd_mew_all"]["input_hex"])
victini = bytes.fromhex(files["g5_pgf_victini"]["input_hex"])
pgt = bytes.fromhex(files["g4_pgt"]["input_hex"])


def make(entries, method):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", method) as z:
        for name, data in entries:
            if data is None:
                z.writestr(zipfile.ZipInfo(name), b"")  # folder
            else:
                z.writestr(name, data)
    return b.getvalue()


pack = [("Gen 4/", None), ("Gen 4/mew.pcd", mew), ("Gen 5/victini.pgf", victini), ("Gen 4/gift.pgt", pgt),
        ("readme.txt", b"Synthetic test pack.\n" * 40), ("__MACOSX/Gen 4/._mew.pcd", b"\0" * 82), ("notes.doc", b"x")]
out = {
    "about": "zips of synthetic events (formats.json refs), made by Tools/zip_vector.py",
    "cases": [
        {"name": "deflated pack", "zip_hex": make(pack, zipfile.ZIP_DEFLATED).hex(),
         "added": ["mew.pcd", "victini.pgf"], "skipped": ["gift.pgt", "notes.doc"]},
        {"name": "stored pack", "zip_hex": make(pack, zipfile.ZIP_STORED).hex(),
         "added": ["mew.pcd", "victini.pgf"], "skipped": ["gift.pgt", "notes.doc"]},
    ],
    "entries": {"readme.txt": (b"Synthetic test pack.\n" * 40).hex(), "Gen 4/mew.pcd": mew.hex()},
}
json.dump(out, sys.stdout, indent=1)
print()

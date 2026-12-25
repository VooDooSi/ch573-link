"""Gets the Bluetooth LE library of WCH into common/wch_ble.

    python get_wch_ble.py                  # downloads the CH573EVT package (v2.4)
    python get_wch_ble.py CH573EVT.ZIP     # or takes your own copy

The library is not in this repository: WCH allows its use only on WCH chips.
The package comes from a copy on GitHub, because the pages of WCH have no fixed address for it. The checksums make sure of the version.
"""
import hashlib
import io
import pathlib
import sys
import urllib.request
import zipfile

URL = ("https://raw.githubusercontent.com/cjacker/ch5xx_riscv_ble_evt_makefile_gcc_project_template/"
       "75fa7252c272cb1e698d2cbfb96518319a5db491/CH573EVT.ZIP")
FILES = {
    "CH57xBLE_LIB.h": "e36fc80328c16654b7a7fb92a6ea94a58aad74cbdf30ab2c8d9e109ffdb72688",
    "LIBCH57xBLE.a": "419224cc2866bba3828f534a633a0b29c76016c2ba5208d7030b8b7b6c8ff061",
}

if len(sys.argv) > 1:
    package = pathlib.Path(sys.argv[1]).read_bytes()
else:
    print("Downloading", URL)
    try:
        with urllib.request.urlopen(URL, timeout=60) as response:
            package = response.read()
    except OSError as error:
        sys.exit(f"Download failed: {error}\nGet CH573EVT.ZIP from wch-ic.com and run: python get_wch_ble.py CH573EVT.ZIP")

found = {}
with zipfile.ZipFile(io.BytesIO(package)) as archive:
    for name in FILES:
        found[name] = archive.read(f"EVT/EXAM/BLE/LIB/{name}")
        if hashlib.sha256(found[name]).hexdigest() != FILES[name]:
            sys.exit(f"{name} is a different version, nothing written.")

target = pathlib.Path(__file__).parent / "common" / "wch_ble"
target.mkdir(parents=True, exist_ok=True)
for name, data in found.items():
    (target / name).write_bytes(data)
print("Written to", target)

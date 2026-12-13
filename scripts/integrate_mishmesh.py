#!/usr/bin/env python3
"""Import the pinned MishMesh source delta on top of PowerSaving v18.

Run from a clean checkout of the integration branch. This does not publish,
flash, or modify any other branch. All merges and checks are prepared before
writing files. An unknown conflict stops the import; never use --union blindly.
"""
import argparse
import difflib
import os
from pathlib import Path
import re
import subprocess
import tempfile

BASE = "81dbae592ffad40b4212bc0b37e82b38da08f4bc"
PS = "ec78b0b341b5ccc049a1abf62073bae2c16ba3a8"
MM = "1809e67429e2facb68155fb6c23ee9f127e7b6c6"
BASE_URL = "https://github.com/meshcore-dev/MeshCore.git"
MM_URL = "https://github.com/burakcan/MeshCore-mishmesh.git"
PS_URL = "https://github.com/IoTThinks/MeshCore.git"
GXP = "src/helpers/ui/GxEPDDisplay.cpp"
PREFS = "examples/companion_radio/NodePrefs.h"
MYMESH = "examples/companion_radio/MyMesh.cpp"
GPS = "src/helpers/sensors/MicroNMEALocationProvider.h"
WIO = "variants/wio-tracker-l1/platformio.ini"
STUB = "test/mocks/CommonRadioPrefsStub.cpp"


def git(*args):
    return subprocess.check_output(["git", *args])


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def fetch_commit(url, sha):
    if subprocess.run(["git", "cat-file", "-e", sha + "^{commit}"],
                      stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode:
        subprocess.run(["git", "fetch", "--no-tags", "--depth=1", url, sha], check=True)
    require(git("rev-parse", sha + "^{commit}").decode().strip() == sha,
            "Unexpected source revision " + sha)


def tree(ref):
    result = {}
    for entry in git("ls-tree", "-r", "-z", ref).split(b"\0"):
        if not entry:
            continue
        meta, path = entry.split(b"\t", 1)
        mode, kind, oid = meta.decode().split()
        result[path.decode("utf-8")] = (mode, kind, oid)
    return result


def blob(entry):
    return git("cat-file", "blob", entry[2]) if entry else None


def replace_once(text, old, new, label):
    require(text.count(old) == 1, "Expected exactly one anchor: " + label)
    return text.replace(old, new, 1)


def insertion_edits(base, side):
    edits = {}
    for tag, i, j, k, l in difflib.SequenceMatcher(
            None, base, side, autojunk=False).get_opcodes():
        if tag == "insert":
            edits[i] = side[k:l]
        elif tag != "equal":
            return None
    return edits


def combine_insertions(base, ours, theirs, reverse=False):
    """Combine insert-only conflicts; reject replacements and deletions."""
    b, p, m = [s.splitlines(keepends=True) for s in (base, ours, theirs)]
    pe, me = insertion_edits(b, p), insertion_edits(b, m)
    if pe is None or me is None:
        return None
    out = []
    for i in range(len(b) + 1):
        a, c = pe.get(i, []), me.get(i, [])
        if a == c:
            out.extend(a)
        elif reverse:
            out.extend(c + a)
        else:
            out.extend(a + c)
        if i < len(b):
            out.append(b[i])
    return "".join(out)


CONFLICT = re.compile(
    r"^<<<<<<< PS\n(.*?)^\|\|\|\|\|\|\| BASE\n(.*?)^=======\n(.*?)^>>>>>>> MM\n",
    re.M | re.S,
)
INSERTION_CONFLICTS = {
    MYMESH, PREFS, "src/helpers/sensors/LocationProvider.h", "platformio.ini"
}


def resolve_conflict(path, ours, base, theirs):
    # Both projects extend the same initializer list with independent members.
    if path == PREFS and "NodePrefs() :" in base:
        old = "gps(this), companion(this), power(this), custom(&radio)"
        want = "gps(this), mm(this), companion(this), power(this), custom(&radio)"
        if old in ours and "mm(this)" in theirs:
            return replace_once(ours, old, want, "NodePrefs constructor")
    if path in INSERTION_CONFLICTS:
        return combine_insertions(base, ours, theirs, reverse=(path == MYMESH))
    return None


def merge_text(path, base, ours, theirs):
    with tempfile.TemporaryDirectory() as d:
        files = [Path(d) / n for n in ("ours", "base", "theirs")]
        for f, data in zip(files, (ours, base, theirs)):
            f.write_bytes(data)
        proc = subprocess.run(
            ["git", "merge-file", "-p", "--diff3", "-L", "PS", "-L", "BASE",
             "-L", "MM", *map(str, files)], capture_output=True)
    if proc.returncode == 0:
        return proc.stdout
    require(0 < proc.returncode < 128, f"merge-file failed for {path}: {proc.stderr!r}")
    text = proc.stdout.decode("utf-8")
    unresolved = []
    def resolve(match):
        result = resolve_conflict(path, *match.groups())
        if result is None:
            unresolved.append(match.group(0))
            return match.group(0)
        return result
    text = CONFLICT.sub(resolve, text)
    require(not unresolved and not re.search(r"^<<<<<<< ", text, re.M),
            "Unresolved conflict in " + path + "\n" + "\n".join(unresolved))
    return text.encode()


def merge_eink(base, ours, theirs):
    """Keep PS18's separate power/blank calls and MM's retained sleep frame."""
    b, p, m = [s.decode() for s in (base, ours, theirs)]
    start = "void GxEPDDisplay::turnOff()"
    ps_start = "void GxEPDDisplay::powerOff()"
    end = "void GxEPDDisplay::clear()"
    b0, b1 = b.index(start), b.index(end)
    p0, p1 = p.index(ps_start), p.index(end)
    m0, m1 = m.index(start), m.index(end)
    require(b[:b0] == p[:p0] and b[b1:] == p[p1:],
            "Unexpected PS18 E-ink edits outside power methods")
    block = p[p0:p1]
    require("if (_retain_when_off) return;" in m[m0:m1], "Missing MM sleep-face gate")
    block = replace_once(block, "  _isOn = false;\n",
                         "  _isOn = false;\n  if (_retain_when_off) return;\n",
                         "E-ink retain frame")
    return (m[:m0] + block + m[m1:]).encode()


def merge_build(theirs):
    # Retain MishMesh's two independent firmware versions and preserve both
    # upstream ESP32 artifact naming schemes.
    text = theirs.decode()
    old = (
        '    cp .pio/build/$1/firmware.bin out/${FIRMWARE_FILENAME}.bin 2>/dev/null || true\n'
        '    cp .pio/build/$1/firmware-merged.bin out/${FIRMWARE_FILENAME}-merged.bin 2>/dev/null || true\n'
    ).replace("\\$", "$")
    extra = (
        '    cp .pio/build/$1/firmware.bin out/${FIRMWARE_FILENAME}-upgrade.bin 2>/dev/null || true\n'
        '    cp .pio/build/$1/firmware-merged.bin out/${FIRMWARE_FILENAME}-freshInstall-merged.bin 2>/dev/null || true\n'
    ).replace("\\$", "$")
    return replace_once(text, old, old + extra, "ESP32 packaging").encode()


def merge_entry(path, base, ours, theirs):
    if ours == base:
        return (theirs[0], blob(theirs)) if theirs else None
    if ours == theirs:
        return (ours[0], blob(ours)) if ours else None
    require(base and ours and theirs, "Unexpected add/delete conflict: " + path)
    require(all(e[1] == "blob" for e in (base, ours, theirs)), "Non-blob: " + path)
    mode = ours[0] if theirs[0] == base[0] else theirs[0]
    require(ours[0] == base[0] or theirs[0] == base[0] or ours[0] == theirs[0],
            "Mode conflict: " + path)
    b, p, m = map(blob, (base, ours, theirs))
    if path == GXP:
        data = merge_eink(b, p, m)
    elif path == "build.sh":
        data = merge_build(m)
    else:
        data = merge_text(path, b, p, m)
    return mode, data


def apply_integration_fixes(plan):
    def edit(path, fn):
        require(path in plan and plan[path], "Missing merged file " + path)
        mode, data = plan[path]
        plan[path] = mode, fn(data.decode()).encode()

    def radio(text):
        old = (
            "void MyMesh::uiApplyRadioParams() {\n"
            "  radio_driver.setParams(_prefs.freq, _prefs.bw, _prefs.sf, _prefs.cr);\n"
            "  radio_driver.setTxPower(_prefs.tx_power_dbm);\n"
            "}"
        )
        new = old[:-1] + (
            "  // Recalculate receive duty-cycle timing for the new SF/BW.\n"
            "  _prefs.getRadioPrefs()->applyRxPowerSaving(_prefs.sf, _prefs.bw);\n}"
        )
        text = replace_once(text, old, new, "on-device radio apply")
        require("isRxPowerSavingCalibrationActive()" in text,
                "PS18 pending-work guard was lost")
        return text
    edit(MYMESH, radio)

    def gps(text):
        old = "if (_time_sync_enabled && _time_sync_needed && time_valid > 2) {"
        new = (
            "if (!_time_sync_enabled && _time_sync_needed && time_valid > 2"
            " && isPowerSavingEnabled()) {\n"
            "                // A valid fix can finish a GPS wake without writing the RTC.\n"
            "                _time_sync_needed = false;\n"
            "                _last_time_sync = millis();\n"
            "            } else if (_time_sync_enabled && _time_sync_needed && time_valid > 2) {"
        )
        return replace_once(text, old, new, "GPS manual clock / sleep")
    edit(GPS, gps)

    def wio(text):
        # The PS18 stock USB environment gained explicit I2C bus pins.
        # The separate MishMesh USB environment does not inherit it.
        label = "[env:WioTrackerL1_companion_radio_usb_mishmesh]"
        before, sep, after = text.partition(label)
        require(sep, "MishMesh Wio USB environment missing")
        section, next_header, rest = after.partition("\n[")
        if "-D ENV_PIN_SDA=PIN_WIRE1_SDA" not in section:
            section = replace_once(section, "  -D MISHMESH_FAST_FLUSH_HZ=1000000",
                "  -D ENV_PIN_SDA=PIN_WIRE1_SDA\n"
                "  -D ENV_PIN_SCL=PIN_WIRE1_SCL\n"
                "  -D MISHMESH_FAST_FLUSH_HZ=1000000", "Wio USB I2C")
        return before + sep + section + next_header + rest
    edit(WIO, wio)

    def stub(text):
        # The native MishMesh tests deliberately use a host radio-prefs stub.
        return text + (
            "\nbool CommonRadioPrefs::applyRxPowerSaving(uint8_t, float) { return false; }\n"
            "bool CommonRadioPrefs::isRxPowerSavingCalibrationActive() const { return false; }\n"
        )
    edit(STUB, stub)

    prefs = plan[PREFS][1].decode()
    for token in ('def("power", power)', 'def("mm", mm)', 'mm(this)', 'power(this)'):
        require(prefs.count(token) == 1, "Missing or duplicate prefs: " + token)
    require("class RxPowerSavingConfig" in prefs or "RxPowerSavingConfig rxps;" in prefs,
            "RXPS prefs missing")


def excluded(path):
    # Do not import external release/deploy workflows or overwrite the base README.
    return path.startswith(".github/") or path == "README.md"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--check", action="store_true", help="Resolve all files without writing")
    parser.add_argument("--stage", action="store_true", help="Stage only generated source files")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return
    os.chdir(git("rev-parse", "--show-toplevel").decode().strip())
    require(not git("status", "--porcelain"), "Integration requires a clean working tree")
    fetch_commit(PS_URL, PS)
    fetch_commit(BASE_URL, BASE)
    fetch_commit(MM_URL, MM)
    b, p, m, current = map(tree, (BASE, PS, MM, "HEAD"))
    plan = {}
    for path in sorted(set(b) | set(m)):
        if excluded(path) or b.get(path) == m.get(path) or p.get(path) == m.get(path):
            continue
        require(current.get(path) == p.get(path),
                "Working branch already changed source path: " + path)
        merged = merge_entry(path, b.get(path), p.get(path), m.get(path))
        if merged:
            require(merged[0] in ("100644", "100755"), "Unsupported file mode: " + path)
        plan[path] = merged
    apply_integration_fixes(plan)
    print(f"Prepared {len(plan)} source changes from MishMesh {MM[:12]} on PS18 {PS[:12]}")
    if args.check:
        return
    for name, result in plan.items():
        path = Path(name)
        if result is None:
            path.unlink()
        else:
            mode, data = result
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
            path.chmod(0o755 if mode == "100755" else 0o644)
    if args.stage:
        for i in range(0, len(plan), 100):
            subprocess.run(["git", "add", "-A", "-f", "--", *list(plan)[i:i+100]], check=True)
    print("Source import complete. Firmware build and hardware validation still required.")


def self_test():
    assert combine_insertions("a\nb\n", "a\np\nb\n", "a\nm\nb\n") == "a\np\nm\nb\n"
    assert combine_insertions("a\n", "b\n", "c\n") is None
    assert merge_text("ordinary", b"a\nb\nc\n", b"A\nb\nc\n", b"a\nb\nC\n") == b"A\nb\nC\n"
    assert merge_text(MYMESH, b"a\nb\n", b"a\np\nb\n", b"a\nm\nb\n") == b"a\nm\np\nb\n"
    try:
        merge_text("ordinary", b"a\n", b"b\n", b"c\n")
    except RuntimeError:
        pass
    else:
        raise AssertionError("Unexpected conflict accepted")
    print("Integration merge self-tests passed")


if __name__ == "__main__":
    main()

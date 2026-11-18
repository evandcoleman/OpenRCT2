"""Side-by-side review sheets: each open-mode tour screenshot next to its RCT2-mode twin, at native pixels (M15 step 13).

    python3 -I tools/zoo-art/compare_sheet.py OPEN_DIR RCT2_DIR OUT_DIR [--prefix rct2-m15-]

OPEN_DIR and RCT2_DIR are run_audit_tours.sh output folders (one sub-folder per tour). For every screenshot name
found in both, OUT_DIR gets `<prefix><name>.png`: open on the left, RCT2 on the right, an 8 px divider between, no
scaling. A sheet shows RCT2 art, so it stays local and gitignored (D-2308; keep the `rct2-` prefix under
docs/zoo/screenshots). Names found on one side only are listed, and the exit status is their count.
"""
import argparse
import glob
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zoo_common  # noqa: E402

DIVIDER = 8
DIVIDER_RGBA = bytes((255, 0, 255, 255))
BACKGROUND_RGBA = bytes((0, 0, 0, 255))


def screenshots(root):
    """{file name: path} for every tour screenshot under a run_audit_tours.sh output folder."""
    return {os.path.basename(p): p for p in glob.glob(os.path.join(root, "*", "*.png"))}


def side_by_side(left, right):
    """Two (w, h, rgba rows) images placed left and right, top-aligned; returns (w, h, rows)."""
    (lw, lh, lrows), (rw, rh, rrows) = left, right
    height = max(lh, rh)

    def row(rows, width, y):
        return bytes(rows[y]) if y < len(rows) else BACKGROUND_RGBA * width

    out = [row(lrows, lw, y) + DIVIDER_RGBA * DIVIDER + row(rrows, rw, y) for y in range(height)]
    return lw + DIVIDER + rw, height, out


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("open_dir")
    parser.add_argument("rct2_dir")
    parser.add_argument("out_dir")
    parser.add_argument("--prefix", default="rct2-m15-")
    args = parser.parse_args(argv)

    open_shots, rct2_shots = screenshots(args.open_dir), screenshots(args.rct2_dir)
    os.makedirs(args.out_dir, exist_ok=True)
    for name in sorted(set(open_shots) & set(rct2_shots)):
        w, h, rows = side_by_side(zoo_common.read_png(open_shots[name]), zoo_common.read_png(rct2_shots[name]))
        zoo_common.write_png(os.path.join(args.out_dir, args.prefix + name), w, h, rows)
    unmatched = sorted(set(open_shots) ^ set(rct2_shots))
    for name in unmatched:
        print("only in %s: %s" % ("open" if name in open_shots else "rct2", name))
    print("%d sheet(s), %d unmatched" % (len(set(open_shots) & set(rct2_shots)), len(unmatched)))
    return len(unmatched)


if __name__ == "__main__":
    sys.exit(main())

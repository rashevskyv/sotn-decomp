#!/usr/bin/env bash
# linux_python.sh STAGE_DIR: STAGE_DIR/es-python + es-python-lib/, a private copy of
# this build machine's Python 3, Pillow, PyYAML and NumPy (Debian/Ubuntu packages) with
# the shared libraries they need, so the player needs no Python.
set -euo pipefail

PATH="$PATH:/usr/sbin:/sbin" # ldconfig
STAGE="$1"
D="$STAGE/es-python-lib"
if ! command -v dpkg >/dev/null || ! /usr/bin/python3 -c 'import yaml, numpy, PIL.features as f; assert f.check("raqm")' 2>/dev/null; then
    echo "ERROR: es-python needs Debian/Ubuntu with python3-pil, python3-yaml, python3-numpy and libraqm0 (apt install python3-pil python3-yaml python3-numpy libraqm0)" >&2
    exit 1
fi
VER="$(/usr/bin/python3 -c 'import sys; print("%d.%d" % sys.version_info[:2])')"
DIST=/usr/lib/python3/dist-packages
mkdir -p "$D/bin" "$D/lib/python$VER" "$D/lib/python3/dist-packages" "$D/licenses"

cp -L /usr/bin/python3 "$D/bin/python3"
tar -C "/usr/lib/python$VER" -h --exclude=__pycache__ --exclude=test --exclude=idlelib \
    --exclude=tkinter --exclude=turtledemo --exclude='config-*' --exclude=ensurepip \
    --exclude=pydoc_data --exclude=sitecustomize.py \
    --exclude='_tkinter*' --exclude='_curses*' --exclude='readline*' --exclude='_dbm*' \
    --exclude='_gdbm*' --exclude='_sqlite3*' --exclude='_ssl*' --exclude='_hashlib*' \
    -cf - . | tar -C "$D/lib/python$VER" -xf -
tar -C "$DIST" -h --exclude=__pycache__ --exclude='*tk*' -cf - PIL yaml |
    tar -C "$D/lib/python3/dist-packages" -xf -
tar -C "$DIST" -h --exclude=__pycache__ --exclude=tests --exclude=f2py --exclude=include -cf - numpy |
    tar -C "$D/lib/python3/dist-packages" -xf -

# Use neutral example paths and a documentation-only IP in the bundled docstrings.
sed -i 's@Users/Barney@Example/Barney@g' "$D/lib/python$VER/ntpath.py"
activate="$D/lib/python$VER/venv/scripts/common/Activate.ps1"
if [[ -f $activate ]]; then
    sed -i 's@C:\\Users\\MyUser@C:\\Example\\MyUser@g' "$activate"
fi
sed -i 's/192\.168\.0\.1"/192.0.2.1"/' "$D/lib/python$VER/urllib/request.py"
sed -i 's/fe80::5054:ff:fe9/2001:db8::1/' "$D/lib/python$VER/uuid.py"
sed -i 's/fe80::822a:a8ff:fe49:470c/2001:db8::1/' "$D/lib/python$VER/urllib/parse.py"

# the libraries of those binaries; Pillow opens raqm and fribidi at run time
extra="$(ldconfig -p | sed -n 's/.*\(libraqm\.so\.0\|libfribidi\.so\.0\) (libc6,x86-64.*=> //p')"
libs="$( { { echo "$D/bin/python3"; find "$D/lib" -name '*.so'; printf '%s\n' $extra; } |
    xargs ldd | sed -n 's/.*=> \(\/[^ ]*\).*/\1/p'; printf '%s\n' $extra; } | sort -u |
    grep -vE '/(libc|libm|libpthread|libdl|librt|libutil|libgcc_s|ld-linux-x86-64)\.so' )"
packages="python$VER python3-pil python3-yaml python3-numpy"
for lib in $libs; do
    cp -L "$lib" "$D/lib/$(basename "$lib")"
    real="$(realpath "$lib")"
    pkg="$( (dpkg -S "$real" 2>/dev/null || dpkg -S "${real#/usr}") | head -n1 | cut -d: -f1)"
    packages="$packages $pkg"
done
for pkg in $(printf '%s\n' $packages | sort -u); do
    cp -L "/usr/share/doc/$pkg/copyright" "$D/licenses/$pkg.txt"
done

cat > "$STAGE/es-python" << EOF
#!/bin/sh
d="\$(cd "\$(dirname "\$0")" && pwd)/es-python-lib"
unset PYTHONPATH PYTHONSTARTUP
PYTHONHOME="\$d" LD_LIBRARY_PATH="\$d/lib" PYTHONDONTWRITEBYTECODE=1 exec "\$d/bin/python3" -s -X utf8 "\$@"
EOF
chmod 755 "$STAGE/es-python" "$D/bin/python3"
"$STAGE/es-python" -c 'import sys, yaml, PIL.Image, PIL.ImageFont, PIL.features
assert PIL.features.check("raqm"), "no raqm"
import lzma, numpy
numpy.random.default_rng(1).random(3)
bad = [p for p in sys.path if p.startswith("/usr/")]
assert not bad, bad'

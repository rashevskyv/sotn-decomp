# SPDX-License-Identifier: AGPL-3.0-or-later
"""es-python.exe of the Windows Data Maker (PyInstaller): `es-python SCRIPT ARGS...` runs one of
the repository tools that spanish.go unpacks from spanish.zip (Spanish pack, map pictures,
armour light)."""
import os
import runpy
import sys

# PyInstaller reads only this file: name every module those tools import.
import argparse, ast, collections, difflib, glob, importlib.util, json, re, shutil  # noqa: F401,E401
import struct, subprocess, time, unicodedata, urllib.request, zlib, yaml  # noqa: F401,E401
import lzma, math, pathlib, numpy  # noqa: F401,E401
from PIL import Image, ImageDraw, ImageFont  # noqa: F401

sys.dont_write_bytecode = True
script = os.path.abspath(sys.argv[1])
sys.argv = sys.argv[1:]
sys.path.insert(0, os.path.dirname(script))
runpy.run_path(script, run_name="__main__")

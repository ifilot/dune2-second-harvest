#!/usr/bin/env python3
"""function_diff_check.py for the drawing rows: real missions with pages,
fonts, sprites and map tiles, and the pages compared (function_diff_screen).
picture_load is stubbed, so what screen_redraw loads is not compared.

  python3 tests/native/dos/function_diff_screen_check.py"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import function_diff_check as check  # noqa: E402

if __name__ == '__main__':
    sys.exit(check.main(screen=True))

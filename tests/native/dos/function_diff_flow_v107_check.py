#!/usr/bin/env python3
"""function_diff_flow_check.py for v1.07: DUNE2.EXE v1.07 under the emulator
against the translation of its source with adaptations-v107.json.

  python3 tests/native/dos/function_diff_flow_v107_check.py

Rows of the table whose function v1.07 does not have are left out. Exit status
77: unicorn, gdb or what make original writes is
missing."""
import os
import sys
from pathlib import Path

os.environ['DIFF_VERSION'] = 'v107'
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parents[2] / 'tools'))
import function_diff_flow_check as check  # noqa: E402

if __name__ == '__main__':
    sys.exit(check.main())

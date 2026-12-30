"""Shared by the adaptations_*check.py files: the lines of src/dune2 with
entries of src/native/dos/adaptations.json applied to them."""
import json
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
CONFIG = Path(os.environ.get('ADAPTATIONS') or ROOT / 'src/native/dos/adaptations.json').resolve()


def config():
    return json.loads(CONFIG.read_text())


def adapted(name, first, last, *idents):
    """Lines first..last of src/dune2/name with the entries `idents` applied;
    each of them must lie inside the range."""
    text = (ROOT / 'src/dune2' / name).read_text(encoding='latin1').split('\n')
    entries = [e for e in config()['adaptations'] if e['id'] in idents and e['file'] == name]
    assert len(entries) == len(idents), (name, idents)
    part = text[first - 1:last]
    for e in sorted(entries, key=lambda e: -e['first_line']):
        assert first <= e['first_line'] <= e['last_line'] <= last, e['id']
        part[e['first_line'] - first:e['last_line'] - first + 1] = e['replacement']
    return '\n'.join(part) + '\n'

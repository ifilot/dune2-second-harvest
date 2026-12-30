#!/usr/bin/env python3
"""The adaptations of v1.07 and the translation of its source.

  PORT_LOWER=<folder of the translator> python3 tests/native/dos/adaptations_v107_check.py

  - src/native/dos/adaptations-v107.json is what adaptations_v107.py makes
    from adaptations.json and the two sources;
  - the translator, over the folder of v1.07 (v107_tree.py), applies every
    entry and lowers every function, and gcc takes every file;
  - rejection: an entry whose line changed is refused.
"""
import json
import os
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import adaptations_check as adaptations  # noqa: E402
import adaptations_v107  # noqa: E402
import v107_tree  # noqa: E402
from adaptations_check import ROOT, check, failures  # noqa: E402

adaptations.WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/adaptations-v107'))


def main():
    config, counts = adaptations_v107.generate()
    check(v107_tree.CONFIG.read_text() == adaptations_v107.text_of(config),
          '%s is not what adaptations_v107.py makes' % v107_tree.CONFIG.name)
    tree = v107_tree.prepare(adaptations.translator())
    status, total, _text = v107_tree.translate(tree, anew=True)
    check(status == 0, 'translator: exit %d' % status)
    for key, value in (('adaptations', len(config['adaptations'])), ('functions_error', 0), ('errors', 0),
                       ('failed', 0), ('compile_failed', 0),
                       ('functions_omitted', sum(map(len, config['omit'].values())))):
        check(total[key] == value, 'translator: %s is %s, not %s' % (key, total[key], value))
    print('adaptations-v107: %d entries (%s); %d files, %d functions lowered, %d left out' % (
        len(config['adaptations']), ', '.join('%d %s' % (n, k) for k, n in counts.items()),
        total['lowered'], total['functions_lowered'], total['functions_omitted']))

    entry = config['adaptations'][-1]
    broken = json.loads(json.dumps(config))
    broken['adaptations'][-1]['sha256'] = '0' * 64
    path = adaptations.WORK / 'broken.json'
    path.write_text(json.dumps(broken))
    status, total, _text = v107_tree.translate(tree, path, anew=True)
    check(status != 0 and total['failed'] > 0, 'rejection: an entry with another hash is accepted')
    print('rejection: the entry %s with another hash is refused' % entry['id'])
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())

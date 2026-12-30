#!/usr/bin/env python3
"""function_diff_check.py for the functions that wait for input or the clock:
every row of TABLE_FLOW equal under one script of events
(function_diff_flow.py), and planted changes found: in the translation, and in
the host's memory behind a call, next to the bytes that are not compared.

  python3 tests/native/dos/function_diff_flow_check.py

Exit status 77: what function_diff_check.py needs is missing."""
import ctypes
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import function_diff_check  # noqa: E402
import slots  # noqa: E402

CASES = 12
# (what, row, file of the translation, old text, new text, a part of the
# difference that must be reported); the texts stand in the function of the
# row. All are in one library: @ is 1 when the row runs with this change, and 0
# while the states are made and in the other rows.
FACTORY = 'ui/factory.c'
PLANTED = [
    ('clock_wait waits one tick longer for each', 'clock_wait', 'engine/time/delay.c', '+ 1U)', '+ 1U + @)', ''),
    ('page_rect_dissolve waits one tick longer for each row', 'page_rect_dissolve', 'scenes/dissolve.c',
     '((uint32_t)delay));', '((uint32_t)delay) + @);', 'clock_'),
    ('the counter of the credits is not marked as gone', 'purchase_run', FACTORY,
     'credit_visible = -1;', 'credit_visible = -1 + @;', 'credit_visible'),
    ('the arrow down scrolls a line too early', 'purchase_next', FACTORY,
     '(purchase_selection < 3)', '(purchase_selection < 3 - @)', 'purchase_'),
    ('the arrow up scrolls the list down', 'purchase_previous', FACTORY,
     'purchase_scroll_by(-1);', 'purchase_scroll_by(-1 + 2 * @);', 'screen'),
    ('a gray item can be ordered', 'purchase_confirm', FACTORY, 'available > 0)', 'available > 0 - 2 * @)', 'purchase_result'),
    ('the frame is not drawn anew', 'purchase_select', FACTORY, 'purchase_highlight(1);', 'purchase_highlight(1 - @);', ''),
    ('one more than the starport has', 'purchase_add', FACTORY,
     'order->quantity < order->item->available)', 'order->quantity < order->item->available + @)', 'factory_orders'),
    ('one credit too much back', 'purchase_remove', FACTORY,
     'player_house_record->credits + order->price)', 'player_house_record->credits + order->price + @)', 'house_pool'),
    ('the ground of a structure one place to the right', 'purchase_detail', FACTORY, 'x++;', 'x += 1 + @;', ''),
    ('out of stock when one is left', 'purchase_quantity', FACTORY,
     '== order->quantity)', '== order->quantity + @)', 'screen'),
    ('another colour behind the list', 'purchase_setup', FACTORY, 'pixel_read(72, 23)', 'pixel_read(72, 23 + @)', 'back'),
    ('no button for an upgrade', 'purchase_build', FACTORY, '(!purchase_price)', '(!purchase_price || @)', 'result'),
    ('the last colour of the gray table is missing', 'purchase_load_gray', FACTORY, '256U);', '256U - @);', 'window_gray'),
]
# (variable or region, byte): a byte of the host changed behind a call of
# brief_win, which must be reported at that place. The first letter of the
# language file name, which is compared up to its end only (P1); then the back
# page, where that call leaves an animation's header: in front of the eight
# bytes left out, behind them, and in the picture.
POKED = (('language_file_name_buffer', 0), ('page_back', 9), ('page_back', 18), ('page_back', 0x8000))


def poked(diff, sides, states, name, offset):
    """The differences brief_win shows with that byte changed, or ''."""
    region = next((r for r in sides.regions if r.name == name), None)
    at = region.host if region else sides.base + sides.symbols[name][0]
    compare = sides.differences

    def differences(*arguments):
        ctypes.c_uint8.from_address(at + offset).value ^= 0x55
        return compare(*arguments)

    sides.differences = differences
    try:
        record = diff.run(sides, states, [('brief_win', [])], 1)['brief_win']
    finally:
        del sides.differences
    return (record['first'] or {}).get('differences', '')


def run(diff, flow, sides, states, entries):
    """CASES cases of each row, and of one of the purchase window its own number."""
    records = {}
    for cases, rows in ((CASES, [e for e in entries if not flow.in_window(e)]),
                        (flow.window.CASES, [e for e in entries if flow.in_window(e)])):
        records.update(diff.parallel(sides, states, rows, cases, slots.AT_ONCE, 2))
    return records


def main():
    lacking = function_diff_check.missing()
    if lacking:
        print('function_diff_flow_check: not run, missing %s' % lacking)
        return 77
    import function_diff as diff
    import function_diff_core as core
    import function_diff_flow as flow
    core.build()
    failures = []
    sides, states = flow.load(False)
    flow.windows(sides, states, flow.table())
    diff.BUDGET, diff.ALARM = None, 120
    records = run(diff, flow, sides, states, flow.table())
    if core.V107:       # functions that v1.07 does not have
        records = {k: r for k, r in records.items() if r.get('error') != 'not on both sides'}
    lines = diff.report(sides, records)
    (core.WORK / 'report-flow.txt').write_text('\n'.join(lines) + '\n')
    (core.WORK / 'report-flow.json').write_text(json.dumps(records, indent=1))
    for text, record in zip(lines, records.values()):
        if diff.verdict(record) != 'equal':
            failures.append(text)
    cases = sum(r['cases'] for r in records.values())
    stopped = sum(sum(r.get('stopped', {}).values()) for r in records.values())
    cut = sum(r.get('cut', 0) for r in records.values())
    if cut:
        failures.append('%d cases were not run' % cut)

    found, planted = 0, len(PLANTED) + len(POKED)
    for name, offset in POKED:
        if "'%s +%X'" % (name, offset) in poked(diff, sides, states, name, offset):
            found += 1
        else:
            failures.append('rejection check: the changed byte %Xh of %s was not found' % (offset, name))
    rows = {name: tokens for name, tokens in reversed(flow.table())}
    try:
        sides, states = flow.load(False, diff.variant('game_mutant.so', diff.planted([p[1:5] for p in PLANTED])))
        entries = [(row, rows[row] + ['!%d' % number]) for number, (_, row, *_) in enumerate(PLANTED, 1)]
        flow.windows(sides, states, entries)
        caught = run(diff, flow, sides, states, entries)
    except diff.Missing as error:
        failures.append('rejection check: nothing to plant, %s' % error)
        caught = {}
    for what, row, _, _, _, part in PLANTED:
        record = caught.get(row, {})
        if record.get('different') and part in record['first']['differences']:
            found += 1
        else:
            failures.append('rejection check: not found: %s: %s' % (what, (record.get('first') or {}).get('differences')))

    for text in failures:
        print(text)
    print('function_diff_flow_check: %d rows: %d cases run, %d stopped on the DOS side, %d failures, '
          '%d of %d planted changes found' % (len(records), cases, stopped, len(failures), found, planted))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())

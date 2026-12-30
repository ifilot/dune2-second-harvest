#!/usr/bin/env python3
"""The places where the game can reach one object through another.

  python3 tools/dune2_port_reach.py [--version v107] [--host PROGRAM] [--out FILE]

The translator (tools/dune2_port_lower.py --all) reports every access that
can leave the object it is derived from, as far as one expression shows it
(reach_sites of its report). This tool makes the table of them:

  - the places of the source as the configuration adapts it, from the
    report of the last --all run (build/port/<version>/report.json);
  - the places that an adaptation has taken away: each file with an
    adaptation is translated again without it, one at a time, and what the
    translator then reports in addition is listed under that adaptation.
    Where the function cannot be translated without the adaptation
    (assembly, pseudo-registers) that is said, and its lines are not
    surveyed;
  - for every object named: where it lies in the original (the public of
    the link map, build/original/{v100,v107}/DUNE2.MAP), what
    follows it there and what lies in front of it, with the module that
    owns bytes without a public name between them;
  - with --host: what follows the object in a host program (nm), and
    whether that is the same neighbour.

An object without a public of its name is a local, a static, a member or
an expression; the table says so and gives no neighbour.
"""
import argparse
import bisect
import json
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VERSIONS = {
    'v100': dict(config='src/native/dos/adaptations.json', map='build/original/v100/DUNE2.MAP',
                 roots=['src/dune2']),
    'v107': dict(config='src/native/dos/adaptations-v107.json', map='build/original/v107/DUNE2.MAP',
                 roots=['src/dune2-v107', 'src/dune2']),
}


class Map:
    """Publics and module parts of a Borland link map, by linear address
    of the loaded image (16 * segment + offset): an index that runs past
    the end of a far data segment goes on in the next one."""

    def __init__(self, path):
        self.publics = {}       # name -> linear address
        self.sorted = []        # [(linear, name)]
        self.parts = []         # [(linear, length, module, class, group)]
        section = None
        for line in Path(path).read_text(errors='replace').splitlines():
            if 'Detailed map of segments' in line:
                section = 'parts'
            elif 'Publics by Name' in line:
                section = 'names'
            elif 'Publics by Value' in line:
                section = 'values'
            elif section == 'parts':
                match = re.match(r'\s*([0-9A-F]{4}):([0-9A-F]{4}) ([0-9A-F]{4}) C=(\S+)\s+S=(\S+)\s+G=(\S+)\s+M=(\S+)',
                                 line)
                if match and int(match.group(3), 16):
                    self.parts.append((int(match.group(1), 16) * 16 + int(match.group(2), 16),
                                       int(match.group(3), 16), match.group(7), match.group(4), match.group(6)))
            elif section == 'values':
                match = re.match(r'\s*([0-9A-F]{4}):([0-9A-F]{4})\s+(?:idle\s+)?(\S+)\s*$', line)
                if match:
                    linear = int(match.group(1), 16) * 16 + int(match.group(2), 16)
                    self.publics.setdefault(match.group(3), linear)
                    self.sorted.append((linear, match.group(3)))
        self.sorted.sort()
        self.parts.sort()

    def part(self, linear):
        for first, length, module, kind, group in self.parts:
            if first <= linear < first + length:
                return module, kind, group
        return None

    def place(self, linear):
        part = self.part(linear)
        if part is None:
            return 'no part of the map'
        return 'DGROUP, %s' % part[0] if part[2] == 'DGROUP' else '%s of %s' % (
            'code' if part[1] == 'CODE' else 'far data', part[0])

    def describe(self, name, size):
        """Where the object lies and its neighbours on both sides."""
        if '_' + name not in self.publics:
            return None
        linear = self.publics['_' + name]
        where = '%05Xh %s' % (linear, self.place(linear))
        index = bisect.bisect_left(self.sorted, (linear, ''))
        front = 'nothing public in front of it'
        if index:
            front = '%s (%s)' % (self.sorted[index - 1][1].lstrip('_'), self.place(self.sorted[index - 1][0]))
        if size is None:
            index = bisect.bisect_right(self.sorted, (linear, '\xff'))
            if index == len(self.sorted):
                return dict(where=where, front=front, behind='nothing public behind it', next=None, gap=None)
            return dict(where=where, front=front, next=None, gap=None,
                        behind='size not known here; the next public is %s, %d bytes from its start'
                        % (self.sorted[index][1].lstrip('_'), self.sorted[index][0] - linear))
        end = linear + size
        index = bisect.bisect_left(self.sorted, (end, ''))
        if index == len(self.sorted):
            return dict(where=where, front=front, behind='nothing public behind it', next=None, gap=None)
        gap = self.sorted[index][0] - end
        behind = '%s (%s)' % (self.sorted[index][1].lstrip('_'), self.place(self.sorted[index][0]))
        if gap:
            owner = self.part(end)
            behind = '%d bytes without a public (%s), then %s' % (gap, owner[0] if owner else 'between two parts',
                                                                 behind)
        return dict(where=where, front=front, behind=behind, next=self.sorted[index][1].lstrip('_'), gap=gap)


class Host:
    """The data symbols of a host program, by address."""

    def __init__(self, program):
        listing = subprocess.run(['nm', '-n', '-S', '--defined-only', str(program)], capture_output=True, text=True,
                                 check=True).stdout
        self.symbols = []
        for line in listing.splitlines():
            match = re.match(r'([0-9a-f]+) ([0-9a-f]+) ([bBdDrRVvC]) (\S+)$', line)
            if match and int(match.group(2), 16):
                self.symbols.append((int(match.group(1), 16), int(match.group(2), 16), match.group(4)))
        self.symbols.sort()
        self.names = {name: (address, size) for address, size, name in self.symbols}

    def describe(self, name):
        if name not in self.names:
            return None
        address, size = self.names[name]
        index = bisect.bisect_left(self.symbols, (address + size, 0, ''))
        if index == len(self.symbols):
            return dict(next=None, gap=None, size=size)
        return dict(next=self.symbols[index][2], gap=self.symbols[index][0] - address - size, size=size)


def source_line(version, file, line):
    name = file.split('src/dune2/', 1)[-1].split('src/dune2-v107/', 1)[-1]
    for root in VERSIONS[version]['roots']:
        path = ROOT / root / name
        if path.is_file():
            lines = path.read_bytes().decode('latin-1').replace('\r\n', '\n').split('\n')
            return lines[line - 1].strip() if 0 < line <= len(lines) else ''
    return ''


def key(site):
    return (site['line'], site['kind'], site['object'], site['detail'])


def translate_without(version, config, entry, index, work):
    """The reach sites that appear in entry's file when the adaptation is
    left out, and the errors of functions that are then not translated."""
    name = entry['file']
    other = dict(config)
    other['adaptations'] = [e for e in config['adaptations'] if e is not entry]
    # The order table names lines by their hash; an entry on the lines of
    # the adaptation no longer fits, and the others of the file stay.
    other['order_sites'] = [e for e in config.get('order_sites') or () if e['file'] == name
                            and not entry['first_line'] <= e['line'] <= entry['last_line']]
    path = work / ('without-%d.json' % index)
    path.write_text(json.dumps(other))
    out = work / ('without-%d' % index)
    source = next(ROOT / root / name for root in VERSIONS[version]['roots'] if (ROOT / root / name).is_file())
    subprocess.run([sys.executable, str(ROOT / 'tools/dune2_port_lower.py'), '--version', version, '--config',
                    str(path), '--out', str(out), str(source)], capture_output=True, text=True)
    report = out / (name + '.json')
    if not report.is_file():
        return None
    return json.loads(report.read_text())


def object_name(text):
    """The global an object text names, if it is a plain name."""
    return text if text and re.fullmatch(r'[A-Za-z_]\w*', text) else None


def neighbours(site, dos, host):
    name = object_name(site['object'])
    lines = []
    found = dos.describe(name, site['size']) if name else None
    if found is None:
        lines.append('DOS: no public of this name (a local, a static, a member or an expression)')
        return lines
    lines.append('DOS: %s; in front of it %s; behind it %s' % (found['where'], found['front'], found['behind']))
    if host is not None:
        there = host.describe(name)
        if there is None:
            lines.append('host: no symbol of this name')
        else:
            same = found['next'] is not None and there['next'] == found['next'] and there['gap'] == found['gap']
            lines.append('host: %d bytes, behind it %s%s: %s' % (
                there['size'], '%d bytes, then ' % there['gap'] if there['gap'] else '', there['next'],
                'the same neighbour at the same distance' if same else 'not the same neighbour'))
    return lines


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--version', default='v100', choices=sorted(VERSIONS))
    parser.add_argument('--host', help='a host program, for the neighbours there')
    parser.add_argument('--out')
    parser.add_argument('--no-adaptations', action='store_true', help='only the places of the adapted source')
    args = parser.parse_args()
    version = VERSIONS[args.version]
    report_path = ROOT / 'build/port' / args.version / 'report.json'
    if not report_path.is_file():
        sys.exit('no %s: run tools/dune2_port_lower.py --all first' % report_path)
    if not (ROOT / version['map']).is_file():
        sys.exit('no %s: see tests/native/lower/order_check.py for the folder of the link' % version['map'])
    report = json.loads(report_path.read_text())
    dos = Map(ROOT / version['map'])
    host = Host(args.host) if args.host else None
    config = json.loads((ROOT / version['config']).read_text())
    out = []
    say = out.append

    base = {}
    for entry in report['files']:
        base[entry['file']] = entry
    sites = [site for entry in report['files'] for site in entry.get('reach_sites', [])]
    total = report['total']
    say('%s: %d files translated; %s; %d indexes that are not constants are not checked'
        % (args.version, total['lowered'], ', '.join('%d %s' % (count, name) for name, count in
                                                     sorted(total.get('checked_indexes', {}).items())),
           total.get('unchecked_indexes', 0)))
    say('')
    say('Places in the source as it is adapted: %d' % len(sites))
    for site in sites:
        say('  %s:%d %s' % (site['file'].split('/', 2)[-1], site['line'], site['function']))
        say('      %s' % source_line(args.version, site['file'], site['line']))
        say('      %s: %s%s; %s' % (site['kind'], site['object'], ' (%d bytes)' % site['size']
                                    if site['size'] is not None else '', site['detail']))
        for line in neighbours(site, dos, host):
            say('      ' + line)
    for entry in report['files']:
        for place in entry.get('unchecked_indexes', []):
            say('  not checked: %s:%d %s: %s' % (place['file'].split('/', 2)[-1], place['line'], place['text'],
                                                 place['reason']))

    if not args.no_adaptations:
        work = ROOT / 'build/port' / ('reach-' + args.version)
        work.mkdir(parents=True, exist_ok=True)
        entries = [entry for entry in config['adaptations'] if entry['file'] in base]
        with ThreadPoolExecutor(8) as pool:
            results = list(pool.map(lambda pair: translate_without(args.version, config, pair[1], pair[0], work),
                                    enumerate(entries)))
        say('')
        say('Places that an adaptation has taken away (each file translated without that one adaptation):')
        hidden = blind = clean = 0
        for entry, result in zip(entries, results):
            name = '%s %s:%d' % (entry.get('id', '-'), entry['file'], entry['first_line'])
            if result is None:
                say('  %s: no report (the file is not translated without it)' % name)
                blind += 1
                continue
            before = base[entry['file']]
            known = {key(site) for site in before.get('reach_sites', [])}
            new = [site for site in result.get('reach_sites', []) if key(site) not in known]
            errors = [(function, e['error']) for function, e in result.get('functions', {}).items()
                      if e['status'] == 'error' and before['functions'].get(function, {}).get('status') != 'error']
            if result.get('status') == 'failed':
                errors.append(('the file', result.get('error', '')))
            if errors:
                blind += 1
                say('  %s: not surveyed, %s is not translated without it (%s)' % (
                    name, errors[0][0], re.sub(r'\s+', ' ', errors[0][1])[:90]))
            if new:
                hidden += 1
            elif not errors:
                clean += 1
            for site in new:
                say('  %s: %s' % (name, entry.get('reason', '')[:100]))
                say('      line %d %s: %s%s; %s' % (site['line'], site['kind'], site['object'],
                                                    ' (%d bytes)' % site['size'] if site['size'] is not None else '',
                                                    site['detail']))
                for line in neighbours(site, dos, host):
                    say('      ' + line)
        say('  %d adaptations: %d hide a place the survey names, %d cannot be surveyed, %d hide none'
            % (len(entries), hidden, blind, clean))
    text = '\n'.join(out) + '\n'
    if args.out:
        Path(args.out).write_text(text)
    else:
        sys.stdout.write(text)
    return 0


if __name__ == '__main__':
    sys.exit(main())

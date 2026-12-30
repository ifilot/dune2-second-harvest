"""Read the question about the printed manual from a screen of the game.

After the first and the seventh campaign level the advisor asks up to three
questions about the manual (mentat_manual_questions, ui/mentscrn.c). Which
one comes is chance, so a play session has to read it. Nothing is read from
the memory of the program and no answer is kept here: the texts, pictures,
palette and font come from the archives of the game (binaries/game-v1.0), and
each question is drawn as the game draws it and compared with the screen.

A question is known only when exactly one text and exactly one picture agree;
in every other case Questions.read returns None and says why.

  python3 tools/dune2_manual_question.py SCREEN.png ...   what is asked there
"""
import re
import struct
import sys
from pathlib import Path

from PIL import Image

import dune2_asset_export as assets
import dune2_version
from dune2_version import ROOT

TEXT_AT = (4, 1)                  # mentat_caption
PICTURE_BOX = (128, 48, 312, 160)  # window 8
ANSWER_BOX = (16, 176, 304, 186)  # window 9, two pixels inside the inner frame
ANSWER_AT = (16, 176)
TOLERANCE = 8                     # per colour channel, as in the play session
SAME = .97                        # of the places of the letters, and of the places beside them
PICTURE_SAME = .85                # the advisor's shoulder and arm cover a corner of the picture
PICTURE_APART = .15               # the next picture must be this much worse


def pairs(version):
    """The two tables of the text codec from the recovered source."""
    source = re.sub(r'/\*.*?\*/', '', version.source('engine/text/textdata.c').read_text(), flags=re.S)
    tables = []
    for name, count in (('text_first', 16), ('text_second', 128)):
        body = re.search(name+r'\[%d\] = \{(.*?)\};' % count, source, re.S).group(1)
        tables.append([ord(c) if c else int(n) for c, n in re.findall(r"'(.)'|(\d+)", body)])
        assert len(tables[-1]) == count, name
    return tables


def movie_of(data, version):
    """An animation. The header of v1.07 has a word more, 0 in every file of
    the game; the decoder of the assets knows the header of v1.0."""
    if version.key != 'v100':
        count, _, _, _, flags = struct.unpack_from('<5H', data)
        assert flags == 0
        offsets = struct.unpack_from('<%dI' % (count+2), data, 10)
        data = data[:8]+struct.pack('<%dI' % (count+2), *(o and o-2 for o in offsets))+data[10+4*(count+2):]
    return assets.decode_wsa(data)


def messages(data, version):
    """All texts of a language file: a table of 16-bit offsets, then packed texts."""
    first, second = pairs(version)
    count = struct.unpack('<H', data[:2])[0]//2
    texts = []
    for start in struct.unpack('<%dH' % count, data[:2*count]):
        text = ''
        for byte in data[start:data.index(b'\0', start)]:
            if byte & 128:
                text += chr(first[byte >> 3 & 15])
                byte = second[byte & 127]
            text += chr(byte)
        texts.append(text)
    return texts


def plain(text):
    """What the game compares of an answer: letters and digits (mentat_key)."""
    return re.sub('[^a-z0-9]', '', text.lower())


def close(a, b):
    return all(abs(x-y) <= TOLERANCE for x, y in zip(a, b))


def pixels(image):
    data = image.tobytes()
    return list(zip(data[0::3], data[1::3], data[2::3]))


class Questions:
    def __init__(self, folder, version=None):
        version = version or dune2_version.get('v100')
        members = {}
        for name in ('ENGLISH.PAK', 'DUNE.PAK', 'MENTAT.PAK', 'ATRE.PAK', 'HARK.PAK', 'ORDOS.PAK', 'MERC.PAK'):
            for member, _, data in assets.parse_pak((Path(folder)/name).read_bytes()):
                members.setdefault(member.upper(), data)
        palette = members['IBM.PAL']
        self.palette = [tuple((v << 2 | v >> 4) for v in palette[3*i:3*i+3]) for i in range(256)]
        self.font = assets.decode_fnt(members['NEW8P.FNT'])
        texts = messages(members['PROTECT.ENG'], version)
        self.list = [tuple(texts[3*q+10:3*q+13]) for q in range(int(texts[0]))]
        self.pictures = {}
        for _, name, _ in self.list:
            if name not in self.pictures:
                movie = movie_of(members[name.upper()], version)
                box = PICTURE_BOX
                assert (movie['width'], movie['height']) == (box[2]-box[0], box[3]-box[1]), name
                self.pictures[name] = [self.palette[i] for i in movie['frames'][0]]

    def letters(self, text):
        """The places of the ink of a line of text, and its width."""
        ink, x = set(), 0
        for char in text:
            glyph = self.font['glyphs'][ord(char)]
            if glyph is None:
                return None
            for i, value in enumerate(glyph['pixels']):
                if value == 1:
                    ink.add((x+i % glyph['width'], i//glyph['width']))
            x += glyph['width']+self.spacing
        return ink, x

    spacing = -1    # the outlines of two letters lie over each other

    def shows(self, screen, text, at, right=300):
        """True when the text stands at that place: its ink is of one colour,
        and up to `right` pixels from there nothing else is of that colour."""
        ink, _ = self.letters(text)
        x0, y0 = at
        colours = [screen.getpixel((x0+x, y0+y)) for x, y in ink]
        colour = max(set(colours), key=colours.count)
        here = {(x, y) for y in range(self.font['height']) for x in range(right)
                if close(screen.getpixel((x0+x, y0+y)), colour)}
        return len(ink & here) >= SAME*len(ink) and len(here-ink) <= (1-SAME)*len(ink)

    def typed(self, screen, text):
        """True when the text stands in the box for the answer. The cursor
        behind it blinks in the colour of the text."""
        return self.shows(screen, text, ANSWER_AT, self.letters(text)[1])

    def box_empty(self, screen):
        """True when the box is there with nothing in it but the cursor."""
        box = screen.crop(ANSWER_BOX)
        paper = box.getpixel((box.width-1, 0))
        frames = [screen.getpixel((x, y)) for y in (170, 174) for x in (100, 200, 300)]
        cursor = self.font['glyphs'][ord('W')]['width']
        rest = box.crop((cursor+1, 0, box.width, box.height))
        return rest.getcolors() == [(rest.width*rest.height, paper)] and paper not in frames \
            and len(set(frames[:3])) == len(set(frames[3:])) == 1

    def read(self, screen):
        """((text, picture, answer), why): the question on the screen or None."""
        texts = [t for t in sorted({q[0] for q in self.list}) if self.shows(screen, t, TEXT_AT)]
        if len(texts) != 1:
            return None, '%d question texts agree with the screen' % len(texts)
        seen = pixels(screen.crop(PICTURE_BOX))
        values = sorted(((sum(map(close, seen, p))/len(seen), n) for n, p in self.pictures.items()), reverse=True)
        said = ', '.join('%s %.3f' % (n, v) for v, n in values[:2])
        if values[0][0] < PICTURE_SAME or values[0][0]-values[1][0] < PICTURE_APART:
            return None, 'no picture agrees with the screen: '+said
        found = [q for q in self.list if q[0] == texts[0] and q[1] == values[0][1]]
        if len({plain(q[2]) for q in found}) != 1:
            return None, '%d questions have this text and this picture' % len(found)
        return found[0], said


if __name__ == '__main__':
    questions = Questions(ROOT/'binaries/game-v1.0')
    for name in sys.argv[1:]:
        with Image.open(name) as image:
            print(name, *questions.read(image.convert('RGB')))

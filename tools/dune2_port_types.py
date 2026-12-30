"""The types and the integer arithmetic of Borland C++ 3.1, large model.

Used by tools/dune2_port_lower.py. Every rule here is one that
tests/native/lower compares with the compiler itself: the sizes, the
promotions, the usual arithmetic conversions with a 16-bit int, the
types of constants, the folding of constant expressions, shifts by
counts of the width or more, and the layout of records and bit-fields.
"""


class LowerError(Exception):
    """Something the translator cannot lower; belongs to one function or
    one declaration."""


# ---------------------------------------------------------------- types

class Type:
    const = False
    volatile = False

    def is_integer(self):
        return False

    def is_pointer(self):
        return False

    def is_scalar(self):
        return self.is_integer() or self.is_pointer()

    def is_record(self):
        return False


class Void(Type):
    def __init__(self, const=False):
        self.const = const

    def key(self):
        return ('void',)


# name: (bits, signed, host type, rank)
INTEGERS = {
    'char': (8, True, 'char', 1),
    'schar': (8, True, 'int8_t', 1),
    'uchar': (8, False, 'uint8_t', 1),
    'int': (16, True, 'int16_t', 2),
    'uint': (16, False, 'uint16_t', 2),
    'long': (32, True, 'int32_t', 3),
    'ulong': (32, False, 'uint32_t', 3),
}


class Int(Type):
    """An integer type. short and enum are int, unsigned short is unsigned:
    the same size and the same conversions."""

    def __init__(self, name, const=False, volatile=False):
        self.name = name
        self.bits, self.signed, self.host, self.rank = INTEGERS[name]
        self.const = const
        self.volatile = volatile

    def is_integer(self):
        return True

    def key(self):
        return ('int', self.name)

    @property
    def minimum(self):
        return -(1 << (self.bits - 1)) if self.signed else 0

    @property
    def maximum(self):
        return (1 << (self.bits - 1)) - 1 if self.signed else (1 << self.bits) - 1

    def wrap(self, value):
        """The value converted to this type, as the compiler does it."""
        value &= (1 << self.bits) - 1
        if self.signed and value >> (self.bits - 1):
            value -= 1 << self.bits
        return value

    def holds(self, other):
        """Whether every value of the other integer type is one of this."""
        return self.minimum <= other.minimum and other.maximum <= self.maximum


CHAR, SCHAR, UCHAR = Int('char'), Int('schar'), Int('uchar')
INT, UINT, LONG, ULONG = Int('int'), Int('uint'), Int('long'), Int('ulong')


class Pointer(Type):
    def __init__(self, target, const=False, volatile=False, huge=False):
        self.target = target
        self.const = const
        self.volatile = volatile
        self.huge = huge

    def is_pointer(self):
        return True

    def key(self):
        return ('ptr', self.target.key(), self.target.const)


class Array(Type):
    def __init__(self, element, length):
        self.element = element
        self.length = length        # None: not known

    def key(self):
        return ('array', self.element.key(), self.length)


class Function(Type):
    def __init__(self, result, parameters, variadic=False, names=None):
        self.result = result
        self.parameters = parameters    # list of types, or None without a prototype
        self.variadic = variadic
        self.names = names or []
        self.interrupt = False

    def key(self):
        return ('function', self.result.key(),
                None if self.parameters is None else tuple(p.key() for p in self.parameters),
                self.variadic)


class Field:
    def __init__(self, name, type, width=None):
        self.name = name
        self.type = type
        self.width = width          # bit-field: number of bits
        self.offset = None          # byte offset in DOS
        self.bit = None             # first bit in the byte at offset
        self.host_offset = None


class RecordDef:
    """A struct or a union: its tag, its fields and its layout."""
    count = 0

    def __init__(self, union, tag):
        RecordDef.count += 1
        self.serial = RecordDef.count
        self.union = union
        self.tag = tag              # None for a record without one
        self.fields = None          # None: not defined yet
        self.name = None            # the tag in the emitted code
        self.library = False        # from a shim header: host layout, no pack
        self.size = None            # bytes in DOS
        self.host_size = None       # bytes on the host
        self.has_pointer = False
        self.has_bits = False
        self.coord = None

    def field(self, name):
        for field in self.fields or ():
            if field.name == name:
                return field
        return None

    def layout(self):
        """Offsets as Borland lays the fields out without -a: one after the
        other, no padding. Bit-fields follow one another bit by bit from
        the low bit of the first byte; where a field would not lie within
        16 bits of the start of the byte it begins in, Borland's place for
        it is not established here and the record is refused."""
        position = 0        # in bits
        host = 0
        largest = largest_host = 0
        self.has_pointer = False
        self.has_bits = False
        for field in self.fields:
            if field.width is not None:
                self.has_bits = True
                if field.width == 0:
                    position = (position + 7) // 8 * 8
                    host = (host + 7) // 8 * 8
                    continue
                if position % 8 + field.width > 16:
                    raise LowerError('bit-field %s of %s: its place in Borland\'s layout is not established'
                                     % (field.name, self.describe()))
                field.offset, field.bit = position // 8, position % 8
                field.host_offset = host // 8
                position += field.width
                host += field.width
            else:
                position = (position + 7) // 8 * 8
                host = (host + 7) // 8 * 8
                field.offset, field.host_offset = position // 8, host // 8
                size = dos_size(field.type)
                host_bytes = host_size(field.type)
                if has_pointer(field.type):
                    self.has_pointer = True
                if self.union:
                    largest = max(largest, size)
                    largest_host = max(largest_host, host_bytes)
                    field.offset = field.host_offset = 0
                else:
                    position += size * 8
                    host += host_bytes * 8
        if self.union:
            if self.has_bits:
                raise LowerError('bit-field in a union: ' + self.describe())
            self.size, self.host_size = largest, largest_host
        else:
            self.size, self.host_size = (position + 7) // 8, (host + 7) // 8

    def describe(self):
        return ('union ' if self.union else 'struct ') + (self.tag or self.name or '(no name)')


class Record(Type):
    """A use of a record type, with its qualifiers."""

    def __init__(self, definition, const=False, volatile=False):
        self.definition = definition
        self.const = const
        self.volatile = volatile

    def is_record(self):
        return True

    def key(self):
        return ('record', self.definition.serial)


class VaList(Type):
    """va_list: the host's own."""

    def key(self):
        return ('va_list',)


def qualified(type, const, volatile):
    """The type with qualifiers added."""
    if not const and not volatile:
        return type
    const, volatile = const or type.const, volatile or type.volatile
    if isinstance(type, Int):
        return Int(type.name, const, volatile)
    if isinstance(type, Pointer):
        return Pointer(type.target, const, volatile, type.huge)
    if isinstance(type, Record):
        return Record(type.definition, const, volatile)
    if isinstance(type, Void):
        return Void(const)
    if isinstance(type, Array):
        return Array(qualified(type.element, const, volatile), type.length)
    return type


def same(a, b):
    """The same type but for qualifiers at the top."""
    return a.key() == b.key()


def has_pointer(type):
    if isinstance(type, (Pointer, VaList)):
        return True
    if isinstance(type, Array):
        return has_pointer(type.element)
    if isinstance(type, Record):
        return type.definition.has_pointer or type.definition.library
    return False


def dos_size(type):
    if isinstance(type, Int):
        return type.bits // 8
    if isinstance(type, Pointer):
        return 4
    if isinstance(type, VaList):
        return 4
    if isinstance(type, Array):
        if type.length is None:
            raise LowerError('size of an array of unknown length')
        return type.length * dos_size(type.element)
    if isinstance(type, Record):
        if type.definition.fields is None:
            raise LowerError('size of the incomplete ' + type.definition.describe())
        return type.definition.size
    raise LowerError('size of a function or of void')


def host_size(type):
    if isinstance(type, Int):
        return type.bits // 8
    if isinstance(type, (Pointer, VaList)):
        return 8 if isinstance(type, Pointer) else 24
    if isinstance(type, Array):
        if type.length is None:
            raise LowerError('size of an array of unknown length')
        return type.length * host_size(type.element)
    if isinstance(type, Record):
        if type.definition.fields is None:
            raise LowerError('size of the incomplete ' + type.definition.describe())
        return type.definition.host_size
    raise LowerError('size of a function or of void')


# ---------------------------------------------------- integer arithmetic

def promote(type):
    """The integer promotions with a 16-bit int: char, signed char,
    unsigned char and short become int, unsigned short becomes unsigned.
    A bit-field promotes as its declared type does (an unsigned bit-field
    of any width becomes unsigned)."""
    if type.rank == 1:
        return INT
    return {'int': INT, 'uint': UINT, 'long': LONG, 'ulong': ULONG}[type.name]


def common(a, b):
    """The usual arithmetic conversions. long holds every unsigned, so
    long with unsigned is long."""
    a, b = promote(a), promote(b)
    for name, type in (('ulong', ULONG), ('long', LONG), ('uint', UINT)):
        if a.name == name or b.name == name:
            return type
    return INT


def constant_type(text):
    """Value and type of an integer constant as written (C89, 16-bit int):
    a decimal constant is int, long or unsigned long; an octal or
    hexadecimal one int, unsigned, long or unsigned long; the suffixes
    remove the candidates that do not have them."""
    body = text.rstrip('uUlL')
    suffix = text[len(body):].lower()
    if body[:2] in ('0x', '0X'):
        value, decimal = int(body, 16), False
    elif len(body) > 1 and body[0] == '0':
        value, decimal = int(body, 8), False
    else:
        value, decimal = int(body, 10), True
    unsigned, long = 'u' in suffix, 'l' in suffix
    if unsigned and long:
        candidates = [ULONG]
    elif long:
        candidates = [LONG, ULONG]
    elif unsigned:
        candidates = [UINT, ULONG]
    elif decimal:
        candidates = [INT, LONG, ULONG]
    else:
        candidates = [INT, UINT, LONG, ULONG]
    for type in candidates:
        if type.minimum <= value <= type.maximum:
            return value, type
    raise LowerError('integer constant too large: ' + text)


SIMPLE_ESCAPES = {'n': 10, 't': 9, 'r': 13, 'a': 7, 'b': 8, 'f': 12, 'v': 11,
                  '\\': 92, "'": 39, '"': 34, '?': 63}


def literal_bytes(body):
    """The bytes of the inside of a character or string literal."""
    out = bytearray()
    index = 0
    while index < len(body):
        char = body[index]
        index += 1
        if char != '\\':
            out.append(ord(char) & 0xff)
            continue
        char = body[index]
        index += 1
        if char in SIMPLE_ESCAPES:
            out.append(SIMPLE_ESCAPES[char])
        elif char in '01234567':
            digits = char
            while len(digits) < 3 and index < len(body) and body[index] in '01234567':
                digits += body[index]
                index += 1
            out.append(int(digits, 8) & 0xff)
        elif char in 'xX':
            # The program has none; Borland's rule for more than two digits
            # is not established here.
            digits = ''
            while index < len(body) and body[index] in '0123456789abcdefABCDEF':
                digits += body[index]
                index += 1
            if not 1 <= len(digits) <= 2:
                raise LowerError('hexadecimal escape with %d digits' % len(digits))
            out.append(int(digits, 16))
        else:
            raise LowerError('escape \\%s' % char)
    return bytes(out)


def character_value(text):
    """A character constant is an int: one character with its sign
    extended, two characters with the first in the low byte."""
    data = literal_bytes(text[1:-1])
    if len(data) == 1:
        return CHAR.wrap(data[0])
    if len(data) == 2:
        return INT.wrap(data[0] | data[1] << 8)
    raise LowerError('character constant of %d characters' % len(data))


class Rules:
    """Switches for the rejection check of the differential test: each
    names one deliberately wrong rule."""
    wrong = frozenset()
    # Whether the checks of every index (LOWER_BOUND_*, LOWER_REACH_* of
    # dos_lower.h) are written into the output: --bounds of the tool.
    bounds = False


def shift_left(type, value, count):
    """Shift folded by the compiler. The count is its low byte. A 16-bit
    one: a count of the width or more gives 0. A 32-bit one is folded as the library routine does it at
    run time: the count is its low byte; from 16 on, the low word shifted
    by the count less 16, modulo 32, becomes the high word."""
    if type.bits == 32:
        count &= 0xff
        if count < 16:
            return type.wrap(value << count)
        count = (count - 16) & 31
        return type.wrap((value & 0xffff) << count << 16) if count < 16 else 0
    count &= 0xff
    if count >= type.bits:
        return 0
    return type.wrap(value << count)


def shift_right(type, value, count):
    fill = -1 if type.signed and value < 0 else 0
    if type.bits == 32:
        count &= 0xff
        if count < 16:
            return type.wrap(value >> count)
        count = (count - 16) & 31
        return type.wrap(value >> 16 >> count) if count < 16 else fill
    count &= 0xff
    if count >= type.bits:
        return fill
    return type.wrap(value >> count)


def divide(a, b):
    """Division as the 8086 does it: toward zero."""
    quotient = abs(a) // abs(b)
    return -quotient if (a < 0) != (b < 0) else quotient


def fold(op, type, a, b):
    """The constant result of a binary operator on two values already
    converted to the common type (for shifts: the promoted left type)."""
    if op == '+':
        return type.wrap(a + b)
    if op == '-':
        return type.wrap(a - b)
    if op == '*':
        return type.wrap(a * b)
    if op in ('/', '%'):
        if b == 0:
            raise LowerError('division of a constant by zero')
        quotient = divide(a, b)
        return type.wrap(quotient if op == '/' else a - quotient * b)
    if op == '&':
        return type.wrap(a & b)
    if op == '|':
        return type.wrap(a | b)
    if op == '^':
        return type.wrap(a ^ b)
    if op == '<<':
        return shift_left(type, a, b)
    if op == '>>':
        return shift_right(type, a, b)
    raise LowerError('operator ' + op)


def compare(op, a, b):
    return int({'<': a < b, '>': a > b, '<=': a <= b, '>=': a >= b,
                '==': a == b, '!=': a != b}[op])

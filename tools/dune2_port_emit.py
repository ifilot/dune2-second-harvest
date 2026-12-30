"""The lowering itself: types every expression of a parsed source file
under the Borland C++ 3.1 large model and writes C17 for a 64-bit host
that computes the same values.

Used by tools/dune2_port_lower.py; the rules are in
docs/classic.md and are compared with the compiler by
tests/native/lower.

An expression is lowered to a host expression with the same value. The
host text of a 16-bit or narrower value may have a wider host type (int),
never a wrong value; a value of type unsigned long always has the host
type uint32_t. Where the width decides the result (wrapping arithmetic,
division, shifts, comparisons, conversions, variadic arguments) the text
carries an explicit conversion.
"""
import collections
import copy
import re

from pycparser import c_ast

from dune2_port_types import (
    CHAR, INT, LONG, UCHAR, UINT, ULONG, SCHAR, Array, Field, Function, Int, LowerError,
    Pointer, Record, RecordDef, Rules, VaList, Void, character_value, common, compare,
    constant_type, dos_size, fold, has_pointer, host_size, literal_bytes, promote,
    qualified, same)

PSEUDO_REGISTERS = frozenset('_AX _BX _CX _DX _SI _DI _BP _SP _CS _DS _ES _SS _FLAGS '
                             '_AL _AH _BL _BH _CL _CH _DL _DH'.split())

# Library routines that reach the hardware or DOS and for which the host
# has no dos_ routine: a function that calls one needs a hand replacement
# or an adaptation. hardware_calls in adaptations.json replaces the list.
HARDWARE = frozenset('int86x intdos intdosx keep enable disable inport outport geninterrupt '
                     'poke pokeb peekb'.split())

# Far pointer macros of dos.h and what stands for them on the host.
FAR_POINTER = {'FP_SEG': 'dos_fp_seg', 'FP_OFF': 'dos_fp_off', 'MK_FP': 'dos_mk_fp'}

# Names of the program that the host cannot have as they are.
RENAMED = {'main': 'dune2_main'}

HOST_RESERVED = frozenset(
    'inline restrict _Bool _Complex _Imaginary _Alignas _Alignof _Atomic _Generic _Noreturn '
    '_Static_assert _Thread_local asm typeof NULL offsetof size_t ptrdiff_t wchar_t va_list '
    'va_start va_arg va_end va_copy int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t '
    'uint64_t intptr_t uintptr_t intmax_t uintmax_t host_service max_align_t unix linux '
    'near far huge cdecl pascal interrupt'.split())

COMPARISONS = ('<', '>', '<=', '>=', '==', '!=')


class Symbol:
    def __init__(self, name, type, kind, storage=None, level=0, coord=None):
        self.name = name
        self.type = type
        self.kind = kind            # var, function, typedef, constant
        self.storage = storage
        self.level = level          # 0: file scope
        self.coord = coord
        self.value = None           # of an enumeration constant
        self.library = False
        self.emit = name            # the name in the generated code
        self.defined = False
        self.memory = level == 0    # a callee or a pointer can reach it
        self.header = False         # declared in a header


class Reach:
    """Where a pointer value comes from, as far as one expression shows
    it: the object (its text and type), how far into it the pointer stands
    (None: not constant), whether it was cast to a pointer to something of
    another size, and how it was made ('array': a declared array,
    'address': & of an object, 'member': & of a member, 'pointer': not
    known). Sizes and offsets are kept twice: in the bytes of DOS, for
    what the original reaches, and in those of the host (a record with a
    pointer is longer there), for the checks of the running program."""

    def __init__(self, name, type, how, offset=0, host_offset=0, recast=False):
        self.name, self.type, self.how, self.recast = name, type, how, recast
        self.offset, self.host_offset = offset, host_offset
        self.size = dos_size_or_none(type) if type is not None else None
        self.host_size = host_size_or_none(type) if type is not None else None

    def moved(self, count, element):
        """The pointer count elements further; count None: not known."""
        step, host_step = dos_size_or_none(element), host_size_or_none(element)
        offset = self.offset + count * step if None not in (count, step, self.offset) else None
        host_offset = self.host_offset + count * host_step if None not in (count, host_step, self.host_offset) \
            else None
        return Reach(self.name, self.type, self.how, offset, host_offset, self.recast)

    def cast(self, recast):
        return Reach(self.name, self.type, self.how, self.offset, self.host_offset, self.recast or recast)

    def left(self):
        """DOS bytes from the pointer to the end of the object, or None."""
        return None if self.size is None or self.offset is None else self.size - self.offset

    def host_left(self):
        """The same in bytes of the host."""
        return None if self.host_size is None or self.host_offset is None else self.host_size - self.host_offset


class X:
    """A lowered expression."""
    __slots__ = ('text', 'type', 'atom', 'lvalue', 'const', 'exact', 'wide', 'bits', 'root',
                 'calls', 'wmem', 'rmem', 'wloc', 'rloc', 'weight', 'zero', 'keep', 'pointer_of',
                 'a_rmem', 'a_rloc', 'heavy', 'label', 'clabel', 'unsure', 'inner', 'chain', 'stepped', 'reach')

    def __init__(self, text, type, atom=False, lvalue=False, const=None, exact=False):
        self.reach = None           # Reach: the object a pointer value comes from
        self.text = text
        self.type = type
        self.atom = atom
        self.lvalue = lvalue
        self.const = const          # value of an integer constant expression
        self.exact = exact          # host type is exactly that of the Borland type
        self.wide = False           # an intptr_t that holds a pointer
        self.bits = None            # width of a bit-field
        self.root = None            # Symbol an lvalue lies in
        self.calls = 0
        self.wmem = False
        self.rmem = False
        self.wloc = frozenset()
        self.rloc = frozenset()
        self.weight = 0
        self.zero = False           # an integer constant expression of value 0
        self.keep = False           # constant that is written as an expression (sizeof)
        self.pointer_of = None      # for wide: text of the pointer
        self.a_rmem = False         # lvalue: what finding its address reads
        self.a_rloc = frozenset()
        # For the order of evaluation (see first_operand).
        self.heavy = False          # holds a call, a widening or a long library routine
        self.label = 0              # Sethi and Ullman's number over what is heavy
        self.clabel = 0             # the same over calls alone
        self.unsure = None          # a shape whose order was not established: what
        self.inner = False          # an assignment or ++ inside
        self.stepped = False        # a ++, -- or += and the like inside
        self.chain = None           # the operator, of + * & | ^ on integers

    def effects_from(self, *others):
        for other in others:
            if other is None:
                continue
            self.heavy = self.heavy or other.heavy
            self.label = max(self.label, other.label)
            self.clabel = max(self.clabel, other.clabel)
            self.unsure = self.unsure or other.unsure
            self.inner = self.inner or other.inner
            self.stepped = self.stepped or other.stepped
            self.calls += other.calls
            self.wmem = self.wmem or other.wmem
            self.rmem = self.rmem or other.rmem
            self.wloc = self.wloc | other.wloc
            self.rloc = self.rloc | other.rloc
        return self

    @property
    def effects(self):
        return bool(self.calls or self.wmem or self.wloc)


def paren(x):
    return x.text if x.atom else '(' + x.text + ')'


def conflict(a, b):
    """Whether the order in which two operands are evaluated can be seen."""
    def one_way(a, b):
        if a.calls and b.calls:
            return 'both operands call'
        if (a.calls or a.wmem) and (b.rmem or b.wmem):
            return 'one operand calls or writes memory that the other may use'
        if a.wloc & (b.rloc | b.wloc):
            return 'one operand changes %s, which the other uses' % ', '.join(sorted(a.wloc & (b.rloc | b.wloc)))
        return None
    return one_way(a, b) or one_way(b, a)


def host_literal(type, value):
    """An integer constant of the host with this value; long constants are
    int on the host, unsigned long ones carry U."""
    if type.name == 'ulong':
        return '%dU' % value
    if value == -2147483648:
        return '(-2147483647 - 1)'
    return str(value)


def string_literal(data):
    out = ['"']
    previous_question = False
    for byte in data:
        char = chr(byte)
        if char == '"' or char == '\\':
            out.append('\\' + char)
        elif char == '?' and previous_question:
            out.append('\\?')
        elif 32 <= byte < 127:
            out.append(char)
        else:
            out.append('\\%03o' % byte)
        previous_question = char == '?'
    out.append('"')
    return ''.join(out)


class Scope:
    def __init__(self, parent=None):
        self.parent = parent
        self.symbols = {}
        self.tags = {}
        self.level = parent.level + 1 if parent else 0

    def find(self, name):
        scope = self
        while scope:
            if name in scope.symbols:
                return scope.symbols[name]
            scope = scope.parent
        return None

    def find_tag(self, name):
        scope = self
        while scope:
            if name in scope.tags:
                return scope.tags[name]
            scope = scope.parent
        return None


class FunctionState:
    def __init__(self, symbol):
        self.symbol = symbol
        self.temps = []
        self.count = 0


class Lowerer:
    """Lowers one translation unit."""

    def __init__(self, source_name, dialect, config, is_shim, relative, own_names=None,
                 header_mode=False):
        self.source_name = source_name      # as #line names it
        self.dialect = dialect
        self.config = config
        self.is_shim = is_shim              # function: file name -> from a shim header
        self.relative = relative            # function: file name -> name for #line
        self.own_names = own_names or set()
        self.header_mode = header_mode
        self.scope = Scope()
        self.out = []
        self.line_file = None
        self.line_number = None
        self.function = None
        self.pending = []                   # record and enum definitions to write first
        self.anonymous = 0
        self.records = []                   # every RecordDef of the program, in order
        self.report = dict(functions={}, pointer_sites=[], order_sites=[], reach_sites=[], notes=[], library={},
                           format_sites=[], omitted_statics=[], record_sizes=[],
                           checked_indexes=collections.Counter(), pointer_indexes=collections.Counter(),
                           unchecked_indexes=[], operand_places=collections.Counter(),
                           conflict_places=collections.Counter(), dismissed_sites=[])
        self.library_declarations = {}      # name -> text for the generated header
        self.library_records = {}
        self.external_declarations = {}     # name -> declaration text, for the consistency check
        self.service_reads = set(config.get('service_reads') or ())
        self.library_names = set(config.get('library_names') or ())
        self.renamed = dict(RENAMED)
        self.renamed.update(config.get('rename') or {})
        self.current_coord = None
        self.order_seen = {}        # (line, kind) -> places met, for the table of orders
        self.loop_bounds = {}       # counter of a for loop around -> (smallest, largest) value
        self.set_once = set()       # locals of the function that one statement sets, and nothing else
        self.pointer_reach = {}     # such a pointer -> Reach of the value it was given
        self.unused = set()
        self.bytes_wanted = False   # the expression being lowered is cut to 8 bits
        self.shift_cut = False
        self.interrupt_lines = set(dialect.interrupt)
        self.huge_lines = set(dialect.huge)
        self.exported_statics = set()
        self.hardware = frozenset(config['hardware_calls']) if 'hardware_calls' in config else HARDWARE

    # ------------------------------------------------------------ output

    def emit(self, text):
        self.out.append(text)

    def line(self, coord):
        """A #line directive when the source position moved."""
        if coord is None or coord.file is None:
            return
        name = self.relative(coord.file)
        if name is None:
            return
        if name == self.line_file and coord.line == self.line_number:
            return
        self.emit('#line %d "%s"' % (coord.line, name))
        self.line_file, self.line_number = name, coord.line

    def advance(self, text):
        """Keeps the count of #line right after text of several lines."""
        if self.line_number is not None:
            self.line_number += text.count('\n') + 1

    def put(self, coord, text):
        self.line(coord)
        self.emit(text)
        self.advance(text)

    def no_value(self, coord, how):
        """The value written where a function that has a type returns
        none. Borland's code leaves in AX (DX:AX) what the last thing
        computed left there, and the caller gets that; the host has no
        such thing (GCC 14 refuses "return;" here)."""
        result = self.function.symbol.type.result
        if not isinstance(result, (Int, Pointer)):
            raise LowerError('a function that returns a record %s' % how)
        self.note(coord, 'the function, of type %s, %s: in DOS the caller gets what AX holds; 0 is written. '
                  'If a caller uses the value, an adaptation must give the right one'
                  % (self.declare(result, '').strip(), how))
        return '0'

    def note(self, coord, text):
        self.report['notes'].append(dict(where=self.where(coord), note=text))

    def where(self, coord):
        if coord is None:
            coord = self.current_coord
        name = self.relative(coord.file) if coord is not None and coord.file else None
        return dict(file=name or (coord.file if coord is not None else None),
                    line=coord.line if coord is not None else None,
                    function=self.function.symbol.name if self.function else None)

    def site(self, kind, coord, detail):
        entry = self.where(coord)
        entry.update(kind=kind, detail=detail)
        self.report['pointer_sites'].append(entry)

    def order_site(self, kind, coord, detail, handled):
        entry = self.where(coord)
        entry.update(kind=kind, detail=detail, handled=handled)
        self.report['order_sites'].append(entry)

    # ------------------------------------------------------------- types

    def host_base(self, type):
        if isinstance(type, Int):
            return type.host
        if isinstance(type, Void):
            return 'void'
        if isinstance(type, VaList):
            return 'va_list'
        if isinstance(type, Record):
            definition = type.definition
            return ('union ' if definition.union else 'struct ') + definition.name
        raise LowerError('no host name for a type')

    def declare(self, type, name=''):
        """The host declaration of name with this type."""
        def walk(type, inner, pointed=False):
            if isinstance(type, Pointer):
                text = '*' + ('const ' if type.const else '') + ('volatile ' if type.volatile else '') + inner
                if isinstance(type.target, (Array, Function)):
                    text = '(' + text + ')'
                return walk(type.target, text.rstrip() if not inner else text, True)
            if isinstance(type, Array):
                return walk(type.element, inner + '[%s]' % ('' if type.length is None else type.length), pointed)
            if isinstance(type, Function):
                if type.parameters is None:
                    parameters = ''
                elif not type.parameters and not type.variadic:
                    parameters = 'void'
                else:
                    names = type.names + [''] * len(type.parameters)
                    parameters = ', '.join(self.declare(p, n or '') for p, n in zip(type.parameters, names))
                    if type.variadic:
                        parameters += ', ...'
                return walk(type.result, inner + '(' + parameters + ')')
            host = self.host_base(type)
            if pointed and isinstance(type, Int) and type.bits > 8:
                # What a pointer points at may lie at any address: the
                # records are packed. dos_int16_t is int16_t without
                # alignment (dos_lower.h).
                host = 'dos_' + host
            base = ('const ' if type.const else '') + ('volatile ' if type.volatile else '') + host
            return base + (' ' + inner if inner else '')
        return walk(type, name)

    def nameless(self, type):
        """The type without the names of parameters, for comparing the
        declarations of one object in several files."""
        if isinstance(type, Pointer):
            return Pointer(self.nameless(type.target), type.const, type.volatile, type.huge)
        if isinstance(type, Array):
            return Array(self.nameless(type.element), type.length)
        if isinstance(type, Function):
            def bare(parameter):
                # const and volatile of a parameter itself do not count.
                if isinstance(parameter, Int):
                    return Int(parameter.name)
                if isinstance(parameter, Pointer):
                    return Pointer(parameter.target, False, False, parameter.huge)
                if isinstance(parameter, Record):
                    return Record(parameter.definition, False, False)
                return parameter
            parameters = None if type.parameters is None else [bare(self.nameless(p)) for p in type.parameters]
            return Function(self.nameless(type.result), parameters, type.variadic)
        return type

    def integer_names(self, names, coord):
        words = sorted(names)
        counts = {w: words.count(w) for w in words}
        unsigned = 'unsigned' in counts
        signed = 'signed' in counts
        rest = [w for w in words if w not in ('unsigned', 'signed')]
        if rest == ['void']:
            return Void()
        if rest == ['char']:
            # signed char is char: Borland takes one for the other in two
            # declarations of the same object.
            return UCHAR if unsigned else CHAR
        if rest in ([], ['int'], ['short'], ['int', 'short']):
            return UINT if unsigned else INT
        if rest in (['long'], ['int', 'long']):
            return ULONG if unsigned else LONG
        raise LowerError('type %s' % ' '.join(names))

    def type_of(self, node):
        """The Borland type that a declarator or type name describes."""
        if isinstance(node, (c_ast.Decl, c_ast.Typename, c_ast.Typedef)):
            return self.type_of(node.type)
        if isinstance(node, c_ast.TypeDecl):
            base = self.type_of(node.type)
            quals = node.quals or []
            return qualified(base, 'const' in quals, 'volatile' in quals)
        if isinstance(node, c_ast.PtrDecl):
            quals = node.quals or []
            coord = node.coord
            huge = coord is not None and (coord.file, coord.line) in self.huge_lines
            return Pointer(self.type_of(node.type), 'const' in quals, 'volatile' in quals, huge)
        if isinstance(node, c_ast.ArrayDecl):
            element = self.type_of(node.type)
            length = None
            if node.dim is not None:
                dim = self.value(node.dim)
                if dim.const is None:
                    raise LowerError('array length is not a constant the tool can fold')
                length = dim.const
            return Array(element, length)
        if isinstance(node, c_ast.FuncDecl):
            result = self.type_of(node.type)
            if node.args is None:
                return Function(result, None)
            parameters, names, variadic = [], [], False
            saved = self.scope
            self.scope = Scope(saved)       # tags declared in a prototype stay there
            try:
                for parameter in node.args.params:
                    if isinstance(parameter, c_ast.EllipsisParam):
                        variadic = True
                        continue
                    type = self.type_of(parameter)
                    if isinstance(type, Void) and not isinstance(parameter.type, c_ast.PtrDecl):
                        continue
                    if isinstance(type, Array):
                        type = Pointer(type.element)
                    elif isinstance(type, Function):
                        type = Pointer(type)
                    parameters.append(type)
                    names.append(getattr(parameter, 'name', None))
            finally:
                self.scope = saved
            return Function(result, parameters, variadic, names)
        if isinstance(node, c_ast.IdentifierType):
            if len(node.names) == 1:
                symbol = self.scope.find(node.names[0])
                if symbol is not None and symbol.kind == 'typedef':
                    return symbol.type
            return self.integer_names(node.names, node.coord)
        if isinstance(node, (c_ast.Struct, c_ast.Union)):
            return Record(self.record(node))
        if isinstance(node, c_ast.Enum):
            self.enumeration(node)
            return INT
        raise LowerError('declarator %s' % type(node).__name__)

    def record(self, node):
        union = isinstance(node, c_ast.Union)
        definition = None
        if node.name:
            definition = self.scope.tags.get(node.name) if node.decls is not None else self.scope.find_tag(node.name)
            if definition is not None and definition.union != union:
                raise LowerError('tag %s is used for a struct and a union' % node.name)
        if definition is None:
            definition = RecordDef(union, node.name)
            definition.coord = node.coord
            definition.library = bool(node.coord and self.is_shim(node.coord.file))
            if node.name:
                # A tag first seen in an inner scope without a definition
                # names a record of the file, as Borland has it.
                scope = self.scope
                if node.decls is None:
                    while scope.parent:
                        scope = scope.parent
                scope.tags[node.name] = definition
                definition.name = ('dos_' if definition.library else '') + node.name
                if self.scope.level > 0 and node.decls is not None and self.scope.find_tag(node.name) is not definition:
                    pass
            else:
                self.anonymous += 1
                definition.name = None
                definition.anonymous = self.anonymous
            definition.local = self.scope.level > 0
            self.records.append(definition)
            if node.decls is None:
                self.pending.append(('forward', definition))
        if node.decls is not None:
            if definition.fields is not None:
                raise LowerError('%s is defined twice' % definition.describe())
            fields = []
            for decl in node.decls:
                if not isinstance(decl, c_ast.Decl):
                    raise LowerError('member of a record: %s' % type(decl).__name__)
                type = self.type_of(decl.type)
                width = None
                if decl.bitsize is not None:
                    size = self.value(decl.bitsize)
                    if size.const is None or not isinstance(type, Int) or type.bits == 32:
                        raise LowerError('bit-field %s' % decl.name)
                    width = size.const
                fields.append(Field(decl.name, type, width))
            definition.fields = fields
            definition.coord = node.coord
            if definition.name is None:
                definition.name = 'dos_anon_%d' % definition.anonymous
                definition.pending_name = True
            definition.layout()
            self.pending.append(('record', definition))
        return definition

    def enumeration(self, node):
        if node.values is None:
            return
        value = -1
        items = []
        for enumerator in node.values.enumerators:
            if enumerator.value is not None:
                given = self.value(enumerator.value)
                if given.const is None:
                    raise LowerError('enumerator %s is not a constant' % enumerator.name)
                value = INT.wrap(given.const)
            else:
                value = INT.wrap(value + 1)
            symbol = Symbol(enumerator.name, INT, 'constant', level=self.scope.level, coord=enumerator.coord)
            symbol.value = value
            symbol.emit = self.host_name(enumerator.name)
            self.scope.symbols[enumerator.name] = symbol
            items.append((symbol.emit, value))
        self.pending.append(('enum', node.name, items, node.coord))

    def host_name(self, name):
        if name in self.renamed:
            return self.renamed[name]
        if name in HOST_RESERVED:
            return name + '_'
        return name

    def flush_pending(self, coord=None, indent=''):
        """Writes the record and enum definitions met since the last call."""
        pending, self.pending = self.pending, []
        for entry in pending:
            if entry[0] == 'forward':
                definition = entry[1]
                if definition.library or definition.name is None:
                    continue
                self.put(definition.coord or coord,
                         '%s%s %s;' % (indent, 'union' if definition.union else 'struct', definition.name))
            elif entry[0] == 'record':
                definition = entry[1]
                if definition.library:
                    self.library_records[definition.name] = self.record_text(definition, '')
                    continue
                self.put(definition.coord or coord, self.record_text(definition, indent))
            else:
                _, tag, items, where = entry
                if where is not None and self.is_shim(where.file):
                    continue
                body = ', '.join('%s = %d' % item for item in items)
                self.put(where or coord, '%senum { %s };%s' % (indent, body, '   /* %s */' % tag if tag else ''))

    def record_text(self, definition, indent):
        lines = ['%s%s %s {' % (indent, 'union' if definition.union else 'struct', definition.name)]
        for field in definition.fields:
            if field.width is not None:
                host = 'uint16_t' if not field.type.signed else 'int16_t'
                lines.append('%s    %s %s:%d;' % (indent, host, field.name or '', field.width))
            else:
                lines.append('%s    %s;' % (indent, self.declare(field.type, field.name)))
        lines.append('%s}%s;' % (indent, ' DOS_BITS_RECORD' if definition.has_bits else ''))
        return '\n'.join(lines)

    # -------------------------------------------------------- conversions

    def literal(self, type, value):
        x = X(host_literal(type, value), type, atom=value >= 0 or value == -2147483648, const=value,
              exact=type.rank == 3)
        x.zero = value == 0
        return x

    def convert(self, x, type, coord=None, explicit=False):
        """The expression converted to the type, as by assignment (or by a
        cast when explicit)."""
        source = x.type
        if isinstance(type, Void):
            y = X('(void)' + paren(x), type)
            return y.effects_from(x)
        if isinstance(type, Int):
            if isinstance(source, Int):
                if x.wide:
                    return self.narrow_wide(x, type, coord)
                if x.const is not None and not x.keep:
                    y = self.literal(type, type.wrap(x.const))
                    return y.effects_from(x)
                if source.name == type.name:
                    return x
                if type.holds(source) and type.name != 'ulong':
                    # Every value stays what it is: the host text serves.
                    y = X(x.text, type, x.atom, const=x.const)
                    y.keep = x.keep
                    return self.widened(y.effects_from(x), source, type)
                y = X('(%s)%s' % (type.host, paren(x)), type, exact=True,
                      const=None if x.const is None else type.wrap(x.const))
                y.keep = x.keep
                return self.widened(y.effects_from(x), source, type)
            if isinstance(source, Pointer):
                return self.pointer_to_integer(x, type, coord)
            raise LowerError('conversion of a record or void to an integer')
        if isinstance(type, Pointer):
            if isinstance(source, Pointer):
                if same(source, type) and (source.target.const == type.target.const or type.target.const):
                    return x
                y = X('(%s)%s' % (self.declare(type), paren(x)), type, exact=True)
                return y.effects_from(x)
            if isinstance(source, Int):
                return self.integer_to_pointer(x, type, coord)
            raise LowerError('conversion of a record or void to a pointer')
        if isinstance(type, Record):
            if isinstance(source, Record) and source.definition is type.definition:
                return x
            raise LowerError('conversion to %s' % type.definition.describe())
        if isinstance(type, VaList):
            if isinstance(source, VaList):
                return x
            raise LowerError('conversion to va_list')
        raise LowerError('conversion to an array or a function')

    def widened(self, y, source, type):
        """Marks a conversion for the order of evaluation: Borland widens
        in AX, which makes the operand weigh as much as a call."""
        if y.const is None and type.bits > source.bits:
            y.heavy = True
            y.label = max(1, y.label)
        return y

    def pointer_to_integer(self, x, type, coord):
        """A pointer cast to an integer. To long or unsigned long: the
        whole pointer, kept as an intptr_t for the arithmetic that follows
        (only its conversion back to a pointer or the difference of two is
        exact on the host). To a 16-bit type: in DOS the offset; here the
        low 16 bits of the host address, which is right for differences and
        for small numbers kept in a pointer."""
        if type.bits == 32:
            y = X('(intptr_t)%s' % paren(x), type)
            y.wide = True
            y.pointer_of = x.text
            self.site('pointer to long', coord, 'kept as intptr_t: ' + x.text)
            return y.effects_from(x)
        y = X('(%s)(uintptr_t)%s' % (type.host, paren(x)), type, exact=True)
        self.site('pointer to 16-bit integer', coord, 'low 16 bits of the host address: ' + x.text)
        return y.effects_from(x)

    def narrow_wide(self, x, type, coord):
        """An intptr_t that holds a pointer is needed as a 32-bit number."""
        if type.bits == 32:
            y = X('(%s)dos_ptr_to_long((void *)%s)' % (type.host, paren(x)), type, exact=True)
            self.site('pointer cut to 32 bits', coord, 'dos_ptr_to_long: ' + x.text)
        else:
            y = X('(%s)%s' % (type.host, paren(x)), type, exact=True)
            self.site('pointer to 16-bit integer', coord, 'low 16 bits of the host address: ' + x.text)
        return y.effects_from(x)

    def integer_to_pointer(self, x, type, coord):
        if x.zero or (x.const == 0 and not x.keep):
            y = X('(%s)0' % self.declare(type), type, exact=True)
            return y.effects_from(x)
        if x.wide:
            y = X('(%s)%s' % (self.declare(type), paren(x)), type, exact=True)
            return y.effects_from(x)
        if x.type.bits == 32:
            y = X('(%s)dos_long_to_ptr(%s)' % (self.declare(type), self.convert(x, ULONG).text), type, exact=True)
            self.site('long to pointer', coord, 'dos_long_to_ptr: ' + x.text)
            return y.effects_from(x)
        y = X('(%s)(uintptr_t)%s' % (self.declare(type), paren(self.convert(x, UINT))), type, exact=True)
        self.site('16-bit integer to pointer', coord, 'the number as a host address: ' + x.text)
        return y.effects_from(x)

    def exact(self, x):
        """The same value with exactly the host type of its Borland type."""
        if x.exact or not isinstance(x.type, Int):
            return x
        if x.wide:
            return self.narrow_wide(x, x.type, None)
        y = X('(%s)%s' % (x.type.host, paren(x)), x.type, exact=True, const=x.const)
        y.keep = x.keep
        return y.effects_from(x)

    def assignable(self, x, type, coord, what):
        """Conversion as by assignment, with a report of what C89 does not
        allow without a cast and Borland lets pass."""
        return self.convert(x, type, coord)

    # -------------------------------------------------------- expressions

    def value(self, node):
        """The lowered expression, used for its value."""
        x = self.expression(node)
        return self.rvalue(x, node.coord)

    def rvalue(self, x, coord=None):
        if isinstance(x.type, Array):
            y = X(x.text, Pointer(x.type.element), x.atom)
            if not x.text.startswith(('"', '(const char *)"')):
                y.reach = Reach(x.text, x.type, 'array')
            return y.effects_from(x)
        if isinstance(x.type, Function):
            y = X(x.text, Pointer(x.type), x.atom)
            return y.effects_from(x)
        if x.lvalue:
            y = X(x.text, x.type, x.atom, const=None, exact=x.bits is None)
            y.effects_from(x)
            if x.root is not None and x.root.name in self.service_reads and x.root.level == 0:
                # No call for the order of evaluation: in DOS the interrupt
                # came at any moment.
                y.text = '(host_service(), %s)' % x.text
                y.atom = True
            y.bits = None
            if x.bits is not None and x.type.rank == 1:
                # A bit-field of a char type is an int in an expression.
                y.type = INT
            if x.root is not None and x.root.level and x.root.name in self.pointer_reach \
                    and x.text == x.root.emit and isinstance(x.type, Pointer):
                y.reach = self.pointer_reach[x.root.name]
            return y
        return x

    def expression(self, node):
        self.current_coord = node.coord or self.current_coord
        method = getattr(self, 'x_' + type(node).__name__, None)
        if method is None:
            raise LowerError('expression %s' % type(node).__name__)
        # Whether the value is cut to 8 bits passes through + - & | ^ only.
        wanted = self.bytes_wanted
        cut, self.shift_cut = self.shift_cut, wanted and isinstance(node, c_ast.BinaryOp) and node.op in ('<<', '>>')
        passes = isinstance(node, c_ast.BinaryOp) and (node.op in ('+', '-', '&', '|', '^') or node.op == '*' and (
            isinstance(node.left, c_ast.Constant) or isinstance(node.right, c_ast.Constant)))
        self.bytes_wanted = wanted and passes
        try:
            x = method(node)
        finally:
            self.bytes_wanted = wanted
            self.shift_cut = cut
        return x

    def byte_value(self, node, type):
        """The lowered expression that is converted to the type next: when
        that has 8 bits, Borland does + - & | ^ at the top in 8 bits."""
        self.bytes_wanted = isinstance(type, Int) and type.bits == 8
        try:
            return self.value(node)
        finally:
            self.bytes_wanted = False

    def x_Constant(self, node):
        if node.type == 'string':
            data = b''.join(literal_bytes(part[1:-1])
                            for part in re.findall(r'"(?:[^"\\]|\\.)*"', node.value))
            x = X(string_literal(data), Array(CHAR, len(data) + 1), atom=True)
            return x
        if node.type == 'char' or node.value.startswith("'"):
            return self.literal(INT, character_value(node.value))
        if node.type in ('float', 'double', 'long double'):
            raise LowerError('floating constant')
        text = node.value
        value, type = constant_type(text)
        if 'decimal-unsigned' in Rules.wrong and type.name == 'long' and value < 65536:
            type = UINT
        return self.literal(type, value)

    def x_ID(self, node):
        name = node.name
        symbol = self.scope.find(name)
        if symbol is None:
            raise LowerError('%s is not declared' % name)
        if name in PSEUDO_REGISTERS and symbol.level == 0:
            raise LowerError('pseudo-register %s' % name)
        if symbol.kind == 'constant':
            x = X(symbol.emit, INT, atom=True, const=symbol.value)
            x.zero = symbol.value == 0
            return x
        if symbol.kind == 'typedef':
            raise LowerError('type name %s in an expression' % name)
        x = X(self.use_name(symbol), symbol.type, atom=True, lvalue=symbol.kind == 'var')
        if symbol.kind == 'var':
            x.root = symbol
            if not isinstance(symbol.type, (Array, Function)):
                if symbol.memory:
                    x.rmem = True
                else:
                    x.rloc = frozenset([name])
            elif symbol.memory or isinstance(symbol.type, Array):
                pass
        return x

    def use_name(self, symbol):
        if symbol.library:
            if symbol.name in FAR_POINTER:
                return FAR_POINTER[symbol.name]
            if symbol.name == '_psp':
                self.site('segment access', None, '_psp')
            count = self.report['library'].get(symbol.name, 0)
            self.report['library'][symbol.name] = count + 1
            return 'dos_' + symbol.name
        return symbol.emit

    def x_Cast(self, node):
        target_node = node.to_type
        type = self.type_name(target_node)
        inner = target_node.type
        if (isinstance(inner, c_ast.TypeDecl) and isinstance(inner.type, c_ast.IdentifierType)
                and inner.type.names == ['__dos_seg']):
            x = self.value(node.expr)
            if not isinstance(x.type, Pointer):
                raise LowerError('(void _seg *) of something that is not a pointer')
            y = X('dos_fp_seg(%s)' % x.text, UINT, atom=True, exact=True)
            self.site('segment of a pointer', node.coord, 'dos_fp_seg: ' + x.text)
            y.calls += 1
            return y.effects_from(x)
        x = self.byte_value(node.expr, type)
        if isinstance(type, Int) and type.bits == 8 and isinstance(node.expr, c_ast.BinaryOp) and x.const is None:
            x.unsure = x.unsure or 'arithmetic cut to 8 bits by a cast'
        if isinstance(type, Pointer) and isinstance(x.type, Int) and not x.wide and x.type.bits == 32 \
                and x.const is None:
            made = self.segment_pointer(node.expr, type, node.coord)
            if made is not None:
                return made
        y = self.convert(x, type, node.coord, explicit=True)
        if x.reach is not None and isinstance(type, Pointer) and isinstance(x.type, Pointer):
            y.reach = x.reach.cast(dos_size_or_none(x.type.target) != dos_size_or_none(type.target))
        elif isinstance(type, Pointer) and isinstance(x.type, Pointer) and isinstance(x.type.target, Record) \
                and not isinstance(type.target, (Void, Function, Record)) \
                and dos_size_or_none(x.type.target) is not None:
            # A pointer to a record taken as a pointer to something else:
            # what is indexed through it should be that one record.
            y.reach = Reach(x.text, x.type.target, 'pointer', recast=True)
        if isinstance(type, Int) and not y.wide and not (y.const is not None and not y.keep):
            y = self.exact(y)
        if isinstance(type, Pointer) and type.huge:
            self.site('huge pointer', node.coord, 'arithmetic on it is done as on any host pointer')
        return y

    def segment_pointer(self, node, type, coord):
        """(pointer type)((long)segment << 16) and the same with an offset
        added or or-ed in: a far pointer made from its parts."""
        def shifted(node):
            while isinstance(node, c_ast.Cast):
                node = node.expr
            if isinstance(node, c_ast.BinaryOp) and node.op == '<<':
                count = self.value(node.right)
                if count.const == 16:
                    return node.left
            return None
        while isinstance(node, c_ast.Cast):
            node = node.expr
        segment, offset = shifted(node), None
        if segment is None and isinstance(node, c_ast.BinaryOp) and node.op in ('+', '|'):
            segment = shifted(node.left)
            offset = node.right
        if segment is None:
            return None
        segment_x = self.convert(self.value(segment), UINT)
        offset_x = self.convert(self.value(offset), UINT) if offset is not None else self.literal(UINT, 0)
        y = X('(%s)dos_mk_fp(%s, %s)' % (self.declare(type), segment_x.text, offset_x.text), type, exact=True)
        y.calls += 1
        self.site('far pointer from a segment', coord, 'dos_mk_fp(%s, %s)' % (segment_x.text, offset_x.text))
        return y.effects_from(segment_x, offset_x)

    def type_name(self, node):
        """The type of a type name in an expression. A record or an
        enumeration defined there has no place in the output; the program
        has none."""
        before = len(self.pending)
        type = self.type_of(node)
        if any(entry[0] != 'forward' for entry in self.pending[before:]):
            raise LowerError('a type is defined inside an expression')
        return type

    def x_UnaryOp(self, node):
        op = node.op
        if op == 'sizeof':
            return self.size_of(node)
        if op == '&':
            x = self.expression(node.expr)
            if isinstance(x.type, Function):
                y = X(x.text, Pointer(x.type), x.atom)
                return y.effects_from(x)
            if not x.lvalue:
                raise LowerError('& of something that is not an object')
            if x.bits is not None:
                raise LowerError('& of a bit-field')
            y = X('&' + paren(x), Pointer(x.type), exact=True)
            if isinstance(node.expr, c_ast.ArrayRef):
                # The address of an element: a pointer into its array.
                y.reach = x.reach
            else:
                y.reach = Reach(x.text, x.type, 'member' if isinstance(node.expr, c_ast.StructRef) else 'address')
            return y.effects_from(self.address_effects(x))
        if op == '*':
            inner = node.expr
            if isinstance(inner, c_ast.Cast) and isinstance(inner.expr, c_ast.FuncCall) \
                    and isinstance(inner.expr.name, c_ast.ID) and inner.expr.name.name == '__dos_va_arg':
                return self.va_arg(node)
            x = self.value(node.expr)
            if not isinstance(x.type, Pointer):
                raise LowerError('* of something that is not a pointer')
            if isinstance(x.type.target, Function):
                y = X(x.text, x.type.target, x.atom)
                return y.effects_from(x)
            if isinstance(x.type.target, Void):
                raise LowerError('* of a pointer to void')
            y = X('*' + paren(x), x.type.target, lvalue=True)
            y.effects_from(x)
            y.a_rmem, y.a_rloc = x.rmem, x.rloc
            y.rmem = True
            return y
        if op in ('++', '--', 'p++', 'p--'):
            return self.increment(node)
        x = self.value(node.expr)
        if op == '!':
            if not x.type.is_scalar():
                raise LowerError('! of a record')
            y = X('!' + paren(x), INT, const=None if x.const is None else int(not x.const))
            if y.const is not None and not x.keep:
                return self.literal(INT, y.const).effects_from(x)
            return y.effects_from(x)
        if not isinstance(x.type, Int):
            raise LowerError('unary %s of something that is not a number' % op)
        if x.wide:
            x = self.narrow_wide(x, x.type, node.coord)
        type = promote(x.type)
        x = self.convert(x, type)
        if op == '+':
            return x
        if x.const is not None:
            value = type.wrap(-x.const if op == '-' else ~x.const)
            if not x.keep:
                return self.literal(type, value).effects_from(x)
        else:
            value = None
        if type.name == 'long' and op == '-':
            text = '(int32_t)(0U - (uint32_t)%s)' % paren(x)
        elif type.rank == 3:
            text = op + paren(x)
        else:
            text = '(%s)(%s%s)' % (type.host, op, paren(x))
        y = X(text, type, exact=True, const=value)
        y.keep = x.keep
        return y.effects_from(x)

    def size_of(self, node):
        operand = node.expr
        if isinstance(operand, c_ast.Typename):
            type = self.type_name(operand)
        else:
            saved = (self.report['pointer_sites'][:], self.report['order_sites'][:],
                     dict(self.report['library']), self.report['notes'][:], self.report['reach_sites'][:])
            x = self.expression(operand)
            # The operand is not evaluated: what it would have reported
            # does not count.
            (self.report['pointer_sites'], self.report['order_sites'], self.report['library'],
             self.report['notes'], self.report['reach_sites']) = saved
            type = x.type
            if x.bits is not None:
                raise LowerError('sizeof of a bit-field')
        if isinstance(type, Array) and type.length is None:
            if isinstance(operand, c_ast.Typename):
                raise LowerError('sizeof of an array type without a length')
            text = 'sizeof(%s)' % x.text
        elif not isinstance(type, (Function, Void)):
            text = 'sizeof(%s)' % self.declare(type)
        if isinstance(type, (Function, Void)):
            raise LowerError('sizeof of a function or void')
        y = X('(uint16_t)' + text, UINT, exact=True)
        y.keep = True
        if isinstance(type, Array) and type.length is None:
            self.site('sizeof', node.coord, 'array whose length the tool does not know: ' + text)
            return y
        if has_pointer(type):
            self.site('sizeof of a record with a pointer', node.coord,
                      '%s: %d bytes in DOS, %d on the host' % (text, dos_size(type), host_size(type)))
            return y
        y.const = UINT.wrap(dos_size(type))
        return y

    def increment(self, node):
        op = node.op
        post = op.startswith('p')
        sign = '+' if op.endswith('++') else '-'
        x = self.expression(node.expr)
        if not x.lvalue:
            raise LowerError('%s of something that is not an object' % op)
        type = x.type
        if not type.is_scalar():
            raise LowerError('%s of a record' % op)
        if not post:
            self.field_value(node, x)
        prefix, target = self.stable(x)
        if isinstance(type, Int) and type.name == 'long':
            # ++ at 2147483647 must wrap without undefined behaviour.
            step = '(%s = (int32_t)((uint32_t)%s %s 1U))' % (target, target, sign)
            if post:
                back = '-' if sign == '+' else '+'
                text = '(%s, (int32_t)((uint32_t)%s %s 1U))' % (step, target, back)
            else:
                text = step
        else:
            text = (target + sign * 2) if post else (sign * 2 + target)
        if prefix:
            text = '(%s, %s)' % (prefix, text)
        y = X(text, type, atom=text.startswith('('), exact=x.bits is None)
        y.effects_from(x)
        y.inner = y.stepped = True
        self.written(y, x)
        return y

    def written(self, y, target):
        """Marks in y that the lvalue target is written."""
        root = target.root
        if root is not None and not root.memory:
            y.wloc = y.wloc | frozenset([root.name])
        else:
            y.wmem = True

    def stable(self, x):
        """Text for an lvalue that is read and then written: (prefix that
        takes its address once, text to use twice). Without side effects in
        the lvalue the text itself serves."""
        if not x.effects:
            return '', paren(x)
        if x.bits is not None:
            raise LowerError('a bit-field with side effects in its address is changed in place')
        temp = self.temp(Pointer(x.type))
        return '%s = &%s' % (temp, paren(x)), '(*%s)' % temp

    def temp(self, type):
        if self.function is None:
            raise LowerError('a temporary is needed outside a function')
        state = self.function
        state.count += 1
        name = 'lower_t%d' % state.count
        state.temps.append(self.declare(type, name))
        return name

    def x_BinaryOp(self, node):
        op = node.op
        if op in ('&&', '||'):
            a, b = self.value(node.left), self.value(node.right)
            if not a.type.is_scalar() or not b.type.is_scalar():
                raise LowerError('%s of a record' % op)
            y = X('(%s %s %s)' % (paren(a), op, paren(b)), INT, atom=True, exact=True)
            if a.const is not None and b.const is not None:
                y.const = int(bool(a.const) and bool(b.const)) if op == '&&' else int(bool(a.const) or bool(b.const))
                if not (a.keep or b.keep):
                    return self.literal(INT, y.const)
                y.keep = True
            return self.weigh(y.effects_from(a, b), a, b)
        a, b = self.value(node.left), self.value(node.right)
        return self.binary(op, a, b, node.coord)

    def ordered(self, a, b, coord, what, build):
        """The text of an operator on two operands, with the order of their
        evaluation made explicit where it can be seen. build(a text, b
        text) gives the operator's text."""
        reason = self.meet(a, b, what, coord)
        if reason is None:
            return build(paren(a), paren(b))
        first, said = self.decided(what, coord, self.first_operand(a, b, what), ('left', 'right'))
        if said:
            self.order_site(what, coord, reason, said)
        elif first is None:
            # Not known: one order is written all the same, so that every
            # host compiler computes the same and nothing is undefined.
            self.order_site(what, coord, reason, OPEN_ORDER % ('left operand', self.open_reason(a, b)))
            first = 'left'
        else:
            self.order_site(what, coord, reason, '%s operand first' % first)
        if first == 'right':
            temp = self.temp(b.type if not b.wide else self.intptr())
            return '(%s = %s, %s)' % (temp, b.text, build(paren(a), temp))
        temp = self.temp(a.type if not a.wide else self.intptr())
        return '(%s = %s, %s)' % (temp, a.text, build(temp, paren(b)))

    def intptr(self):
        return IntPtr()

    def table_entry(self, kind, coord):
        """The entry of the configuration's table of orders (order_sites)
        for this place, if it has one: what the compiled code of the
        original does there."""
        table = self.config.get('order_table')
        if not table:
            return None
        where = self.where(coord)
        if where['file'] != self.config.get('order_file'):
            return None
        key = (where['line'], kind)
        entries = table.get(key)
        if not entries:
            return None
        seen = self.order_seen.get(key, 0)
        self.order_seen[key] = seen + 1
        if seen >= len(entries):
            raise LowerError('order table: line %d has more places of kind %s than the table has entries'
                             % (where['line'], kind))
        return entries[seen]

    def decided(self, kind, coord, model, names):
        """The order to write at a place where two operands can meet:
        (order, text for the report). model is what the rules say, in the
        words of names, or None. An entry of the table decides; where the
        rules decide as well, the two must agree."""
        entry = self.table_entry(kind, coord)
        if entry is None:
            return model, None
        order = entry.get('order')
        if order not in names:
            raise LowerError('order table: "%s" is no order of %s (%s)' % (order, kind, ', '.join(names)))
        if model is not None and model != order:
            raise LowerError('order of evaluation at line %d, %s: the rules say %s first, the compiled code as '
                             'the configuration has it %s first' % (self.where(coord)['line'], kind, model, order))
        return order, '%s first, as the compiled code has it (configuration%s)' % (
            order, '; the rules agree' if model else '; the rules do not decide')

    def keep_reach(self, symbol, value):
        """A local pointer that one statement of the function sets, and
        nothing else, comes from the object that statement names."""
        if symbol is None or symbol.level == 0 or symbol.name not in self.set_once \
                or not isinstance(symbol.type, Pointer) or value.reach is None:
            return
        reach = value.reach
        if isinstance(value.type, Pointer) and not isinstance(symbol.type.target, (Void, Function)) \
                and not isinstance(value.type.target, (Void, Function)) \
                and dos_size_or_none(symbol.type.target) != dos_size_or_none(value.type.target):
            reach = reach.cast(True)
        self.pointer_reach[symbol.name] = reach

    def meet(self, a, b, kind, coord):
        """conflict(a, b) for a place with two operands, and a record of
        the places it dismisses although an operand has an effect: those
        are the ones where the judgement "the operands cannot meet" is the
        translator's own."""
        reason = conflict(a, b)
        self.report['operand_places'][kind] += 1
        if reason is not None:
            self.report['conflict_places'][kind] += 1
        elif a.effects or b.effects:
            def side(x):
                return dict(text=re.sub(r'\s+', ' ', x.text)[:70], calls=x.calls, wmem=bool(x.wmem),
                            rmem=bool(x.rmem), wloc=sorted(x.wloc), rloc=sorted(x.rloc), constant=x.const is not None)
            entry = self.where(coord)
            entry.update(kind=kind, left=side(a), right=side(b))
            self.report['dismissed_sites'].append(entry)
        return reason

    def reach_site(self, kind, coord, reach, detail):
        """A place where an access can leave the object it comes from."""
        entry = self.where(coord)
        entry.update(kind=kind, object=reach.name if reach is not None else None,
                     size=reach.size if reach is not None else None, detail=detail)
        self.report['reach_sites'].append(entry)

    def checked(self, index, text):
        """index inside a check of dos_lower.h: the same value, with what
        the rules of the order of evaluation know of it."""
        wrapped = X(text, index.type, atom=True, exact=index.exact)
        wrapped.effects_from(index)
        for name in ('heavy', 'label', 'clabel', 'unsure', 'inner', 'chain', 'stepped', 'zero', 'keep'):
            setattr(wrapped, name, getattr(index, name))
        self.report['checked_indexes'][text.split('(')[0].rsplit('_', 1)[0]] += 1
        return wrapped if Rules.bounds else index

    def bound(self, index, dimension):
        """The index checked against a dimension known here."""
        return self.checked(index, 'LOWER_BOUND_%s(%s, %d)' % (CHECK_SUFFIX[index.type.host], macro_argument(index),
                                                               dimension))

    def unchecked(self, coord, reason, text):
        """A place where an index is not a constant and no check is
        written."""
        entry = self.where(coord)
        entry.update(reason=reason, text=re.sub(r'\s+', ' ', text)[:80])
        self.report['unchecked_indexes'].append(entry)

    def reach_check(self, base, index, how, coord):
        """The index on a pointer whose object is not known here, checked
        when the program runs against the object the pointer stands in
        (LOWER_REACH_* of dos_lower.h). The pointer is written twice, so
        only one that is read without an effect is checked."""
        if base.calls or base.wmem or base.wloc or index.const is not None:
            if index.const is None:
                self.unchecked(coord, 'the pointer is the result of a call or is changed in the expression',
                               base.text)
            return index
        return self.checked(index, 'LOWER_REACH_%s_%s(%s, %s)' % (how, CHECK_SUFFIX[index.type.host],
                                                                  macro_argument(base), macro_argument(index)))

    def reach_index(self, a, base, index, element, node):
        """The checks of one [] against the object indexed; returns the
        index, wrapped for the run-time check where it is not a constant:
        against the dimension of a declared array, against what is left of
        an object cast or taken by address, against the dimension the
        configuration gives for a pointer (pointer_dimensions), and
        otherwise against the object the pointer stands in when the
        program runs."""
        coord = node.coord
        declared = isinstance(a.type, Array) and a.lvalue
        step = dos_size_or_none(element)
        if declared and a.type.length is not None:
            length = a.type.length
            reach = Reach(a.text, a.type, 'array')
            if index.const is not None:
                if index.const < 0 or index.const >= length:
                    self.reach_site('constant index outside the array', coord, reach,
                                    'index %d, dimension %d%s' % (index.const, length, ' (one behind the end; '
                                    'harmless if only the address is taken)' if index.const == length else ''))
                return index
            low, high = self.loop_bound(node.subscript)
            if high is not None and high >= length:
                self.reach_site('loop bound above the array', coord, reach,
                                'the loop runs the index to %d, dimension %d' % (high, length))
            if low is not None and low < 0:
                self.reach_site('loop bound below the array', coord, reach,
                                'the loop runs the index from %d' % low)
            return self.bound(index, length)
        if declared:
            # The length is not declared here: as a pointer.
            return self.reach_check(a, index, 'AT', coord)
        reach = base.reach
        if reach is not None:
            if reach.recast and reach.type is not None and has_pointer(reach.type) \
                    and not (index.const == 0 and reach.offset == 0):
                self.reach_site('record with a pointer read as another type', coord, reach,
                                'its members lie elsewhere on the host: %d bytes in DOS, %s on the host'
                                % (reach.size, reach.host_size))
            if index.const is not None:
                if reach.offset is not None and step:
                    first = reach.offset + index.const * step
                    if first < 0 or reach.size is not None and first + step > reach.size:
                        self.reach_site('constant index outside the object', coord, reach,
                                        'bytes %+d..%+d of it' % (first, first + step - 1))
                return index
            if reach.recast:
                self.reach_site('object cast to another type and indexed', coord, reach,
                                'elements of %s bytes, index not constant' % step)
            elif reach.how != 'array':
                self.reach_site('address of an object indexed', coord, reach, 'index not constant')
            host_step = host_size_or_none(element)
            if reach.host_left() is not None and host_step:
                return self.bound(index, reach.host_left() // host_step)
            # From a variable offset: against the object when it runs.
            return self.reach_check(base, index, 'AT', coord)
        if index.const is not None and index.const < 0:
            self.reach_site('negative constant index on a pointer', coord, Reach(base.text, None, 'pointer'),
                            'index %d' % index.const)
        dimension = self.pointer_dimension(node.name)
        if dimension is not None:
            if index.const is not None:
                if index.const < 0 or index.const >= dimension:
                    self.reach_site('constant index outside the dimension of a pointer', coord,
                                    Reach(base.text, None, 'pointer'),
                                    'index %d, dimension %d (configuration)' % (index.const, dimension))
                return index
            low, high = self.loop_bound(node.subscript)
            if high is not None and high >= dimension:
                self.reach_site('loop bound above the dimension of a pointer', coord,
                                Reach(base.text, None, 'pointer'),
                                'the loop runs the index to %d, dimension %d (configuration)' % (high, dimension))
            if low is not None and low < 0:
                self.reach_site('loop bound below the dimension of a pointer', coord,
                                Reach(base.text, None, 'pointer'), 'the loop runs the index from %d' % low)
            return self.bound(index, dimension)
        if index.const is None:
            self.report['pointer_indexes'][re.sub(r'\s+', ' ', base.text)[:60]] += 1
        return self.reach_check(base, index, 'AT', coord)

    def pointer_dimension(self, node):
        """The number of elements the configuration gives for a global
        pointer (pointer_dimensions: name to count), or None."""
        table = self.config.get('pointer_dimensions') or {}
        if isinstance(node, c_ast.ID) and node.name in table:
            symbol = self.scope.find(node.name)
            if symbol is not None and symbol.level == 0:
                return int(table[node.name])
        return None

    def constant_of(self, node):
        """The value of a constant expression without a call, or None;
        nothing of it is reported."""
        if not plain_arithmetic(node):
            return None
        saved = {key: copy.copy(value) for key, value in self.report.items() if key != 'functions'}
        try:
            x = self.value(node)
        except LowerError:
            x = None
        self.report.update(saved)
        return None if x is None or x.calls else x.const

    def for_range(self, node):
        """(counter, range in the body, range in the condition) of a for
        statement whose condition tests a variable against a constant,
        alone or as one side of &&: counter < n, <= n, > n, >= n. A range
        is (smallest, largest); None where the statement does not show it
        (the start is taken from counter = constant in the first part).
        That the body does not change the counter is not checked."""
        tests = []
        stack = [node.cond]
        while stack:
            test = stack.pop()
            if isinstance(test, c_ast.BinaryOp) and test.op == '&&':
                stack += [test.right, test.left]
            elif test is not None:
                tests.append(test)
        for position, test in enumerate(tests):
            if not (isinstance(test, c_ast.BinaryOp) and test.op in ('<', '<=', '>', '>=')
                    and isinstance(test.left, c_ast.ID)):
                continue
            limit = self.constant_of(test.right)
            if limit is None:
                continue
            counter = test.left.name
            start = None
            first = node.init.exprs if isinstance(node.init, c_ast.ExprList) else [node.init]
            for part in first:
                if isinstance(part, c_ast.Assignment) and part.op == '=' and isinstance(part.lvalue, c_ast.ID) \
                        and part.lvalue.name == counter:
                    start = self.constant_of(part.rvalue)
            if test.op in ('<', '<='):
                last = limit - (test.op == '<')
                inside, ending = (start, last), (start, last + 1)
            else:
                last = limit + (test.op == '>')
                inside, ending = (last, start), (last - 1, start)
            # In front of the test of the counter the condition sees the
            # value that ends the loop; behind it only those of the body.
            return counter, inside, ending if position else inside
        return None, None, None

    def loop_bound(self, node):
        """(smallest, largest) value of an index that is the counter of a
        for loop around it, or the counter plus or minus a constant; None
        where the loop does not show it (for_range)."""
        add = 0
        if isinstance(node, c_ast.BinaryOp) and node.op in ('+', '-') and isinstance(node.left, c_ast.ID):
            k = self.constant_of(node.right)
            if k is None:
                return None, None
            add, node = (k if node.op == '+' else -k), node.left
        if isinstance(node, c_ast.ID) and node.name in self.loop_bounds:
            low, high = self.loop_bounds[node.name]
            return (None if low is None else low + add, None if high is None else high + add)
        return None, None

    def reach_arguments(self, name, type, raw, values, coord):
        """A pointer given to a routine with a count: the run must stay
        inside the object. Where the object and the place in it are known
        here, the count is compared here or wrapped in LOWER_BOUND; else it
        is wrapped in LOWER_REACH_RUN, which looks the pointer up when the
        program runs."""
        counts = BLOCK_ROUTINES.get(name)
        names = type.names or []
        limits = {}
        runs = []
        for position, x in enumerate(raw):
            if not isinstance(x.type, (Pointer, Array)):
                continue
            if counts is not None:
                where = counts[1] if position in counts[0] else None
            else:
                # The count belongs to the pointer in front of it.
                where = position + 1
                if not (where < len(values) and where < len(names) and names[where]
                        and isinstance(values[where].type, Int)
                        and re.search(r'(length|count|size|bytes|len)$', names[where])):
                    where = None
            if where is None or where >= len(values):
                continue
            reach = x.reach if x.reach is not None and x.reach.how != 'pointer' else None
            count = values[where].const
            left = reach.left() if reach is not None else None
            host_left = reach.host_left() if reach is not None else None
            if reach is not None and count is None and reach.how == 'member':
                self.reach_site('run of variable length from the address of a member', coord, reach,
                                'argument %d of %s' % (position + 1, name))
            if count is not None and left is not None:
                if count > left:
                    self.reach_site('run longer than the object', coord, reach,
                                    '%s: %d bytes, %d are left' % (name, count, left))
                continue
            if count is not None and reach is not None and reach.size is not None:
                self.reach_site('run as long as the object from a variable offset' if count >= reach.size
                                else 'run from a variable offset in an object', coord, reach,
                                '%s: %d bytes' % (name, count))
            if values[where].type.host not in CHECK_SUFFIX:
                self.unchecked(coord, 'count of %s: of type %s' % (name, values[where].type.host), x.text)
            elif host_left is not None:
                limits[where] = min(limits.get(where, host_left), host_left)
            elif x.calls or x.wmem or x.wloc:
                self.unchecked(coord, 'count of %s: the pointer is the result of a call or is changed in the '
                               'expression' % name, x.text)
            else:
                runs.append((where, x))
        for where, left in limits.items():
            values[where] = self.bound(values[where], left + 1)
        for where, x in runs:
            values[where] = self.checked(values[where], 'LOWER_REACH_RUN_%s(%s, %s)' % (
                CHECK_SUFFIX[values[where].type.host], macro_argument(x), macro_argument(values[where])))

    def open_reason(self, a, b):
        return a.unsure or b.unsure or ('an assignment or ++ inside an operand' if a.inner or b.inner else
                                        'no call and no widening in either operand')

    def first_operand(self, a, b, op):
        """Which operand Borland evaluates first, where tests/native/lower
        has established it; None otherwise."""
        return default_order(a, b, op)

    def weigh(self, y, a, b, op=None, type=None):
        """Sets on y, the result of an operator on a and b, what the rules
        of the order of evaluation need (see default_order)."""
        y.heavy = a.heavy or b.heavy
        y.label = sethi_ullman(a.label, b.label) if y.heavy else 0
        y.clabel = sethi_ullman(a.clabel, b.clabel) if a.clabel or b.clabel else 0
        y.unsure = y.unsure or a.unsure or b.unsure
        y.inner = y.inner or a.inner or b.inner
        if y.const is not None:
            return y
        if isinstance(type, Int) and type.rank == 3 and op in ('*', '/', '%', '<<', '>>'):
            # A library routine, or shifts through DX:AX.
            y.heavy = True
            y.label = max(1, y.label)
        if isinstance(type, Int):
            if op in ('+', '&', '|', '^'):
                y.chain = op
            elif op == '-' and b.const is not None:
                y.chain = '+'       # x - 1 is x + -1
            elif op == '*':
                constant = a.const if a.const is not None else b.const
                if constant is None:
                    y.chain = '*'
                elif constant <= 0 or constant & (constant - 1):
                    y.chain = '*?'  # by a constant that is no power of two: not tried
        return y

    def binary(self, op, a, b, coord, build_only=False):
        """a op b for values a and b."""
        pa, pb = isinstance(a.type, Pointer), isinstance(b.type, Pointer)
        if a.wide or b.wide:
            return self.wide_binary(op, a, b, coord)
        if pa or pb:
            return self.pointer_binary(op, a, b, coord)
        if not isinstance(a.type, Int) or not isinstance(b.type, Int):
            raise LowerError('%s of a record' % op)
        if op in ('<<', '>>'):
            return self.shift(op, a, b, coord)
        if a.type.rank == 1 and b.type.rank == 1 and (op in COMPARISONS or op in ('&', '|', '^')) \
                and 'no-bytes' not in Rules.wrong:
            return self.byte_binary(op, a, b, coord)
        type = common(a.type, b.type)
        if 'ushort-int' in Rules.wrong and type.name == 'uint':
            type = INT
        ca, cb = self.convert(a, type), self.convert(b, type)
        if type.rank == 2:
            for one, other, converted in ((a, b, ca), (b, a, cb)):
                if one.type.rank != 1 or one.const is not None or converted is one:
                    continue
                if op in COMPARISONS and other.const is not None or \
                        self.bytes_wanted and op in ('+', '-', '&', '|', '^', '*'):
                    # No widening: Borland compares a byte with a constant
                    # as a byte, and does + - & | ^ in 8 bits where the
                    # result is cut to 8 bits.
                    converted.heavy, converted.label = one.heavy, one.label
        a, b = ca, cb
        keep = a.keep or b.keep
        if op in COMPARISONS:
            value = compare(op, a.const, b.const) if a.const is not None and b.const is not None else None
            if value is not None and not keep:
                return self.literal(INT, value).effects_from(a, b)
            y = X(self.ordered(a, b, coord, op, lambda s, t: '(%s %s %s)' % (s, op, t)), INT, atom=True,
                  exact=True, const=value)
            y.keep = keep
            return self.weigh(y.effects_from(a, b), a, b)
        value = None
        if a.const is not None and b.const is not None:
            value = fold(op, type, a.const, b.const)
            if not keep:
                return self.literal(type, value).effects_from(a, b)
        y = X(self.ordered(a, b, coord, op, lambda s, t: self.arithmetic(op, type, s, t, b)), type, atom=True,
              exact=True, const=value)
        y.keep = keep
        return self.weigh(y.effects_from(a, b), a, b, op, type)

    def byte_binary(self, op, a, b, coord):
        """& | ^ and the comparisons of two operands that are both 8 bits
        wide. Borland does not promote them: the operation is done in 8
        bits, unsigned when either operand is unsigned, and & | ^ give an
        8-bit result. One exception, in the comparisons < > <= >= of a
        char with a constant of type unsigned char: seen as x < K or
        x >= K (x > K being x >= K + 1 and x <= K being x < K + 1), the
        comparison is signed when that K is below 128.
        (tests/native/lower: ARITH2 to 4, BYTES.)"""
        mixed = a.type.signed != b.type.signed
        type = UCHAR if mixed else (CHAR if a.type.signed else UCHAR)
        keep = a.keep or b.keep
        if op in COMPARISONS:
            if mixed and op in ('<', '>', '<=', '>=') and (a.const is None) != (b.const is None):
                constant, other, facing = (b, a, op) if b.const is not None else \
                    (a, b, {'<': '>', '>': '<', '<=': '>=', '>=': '<='}[op])
                if not constant.type.signed:
                    limit = constant.const + (1 if facing in ('>', '<=') else 0)
                    if limit < 128:
                        type = CHAR
            a, b = self.convert(a, type), self.convert(b, type)
            value = compare(op, a.const, b.const) if a.const is not None and b.const is not None else None
            if value is not None and not keep:
                return self.literal(INT, value).effects_from(a, b)
            y = X(self.ordered(a, b, coord, op, lambda s, t: '(%s %s %s)' % (s, op, t)), INT, atom=True,
                  exact=True, const=value)
            y.keep = keep
            return self.weigh(y.effects_from(a, b), a, b)
        a, b = self.convert(a, type), self.convert(b, type)
        value = None
        if a.const is not None and b.const is not None:
            value = type.wrap(fold(op, INT, a.const, b.const))
            if not keep:
                return self.literal(type, value).effects_from(a, b)
        y = X(self.ordered(a, b, coord, op, lambda s, t: '((%s)(%s %s %s))' % (type.host, s, op, t)), type,
              atom=True, exact=True, const=value)
        y.keep = keep
        return self.weigh(y.effects_from(a, b), a, b)

    def arithmetic(self, op, type, s, t, b):
        """Host text of s op t, both already of the common type."""
        host = type.host
        narrow = type.rank < 3
        if op in ('/', '%'):
            if b.const is not None and b.const != 0 and not (type.signed and b.const == -1):
                if narrow:
                    return '((%s)(%s %s %s))' % (host, s, op, t)
                return '(%s %s %s)' % (s, op, t)
            name = 'lower_%s%s%d' % ('' if type.signed else 'u', 'div' if op == '/' else 'mod', type.bits)
            return '%s(%s, %s)' % (name, s, t)
        if narrow:
            if 'no-wrap16' in Rules.wrong and op in '+-*':
                return '(%s %s %s)' % (s, op, t)
            if op == '*' and not type.signed:
                return '((%s)((uint32_t)%s * (uint32_t)%s))' % (host, s, t)
            return '((%s)(%s %s %s))' % (host, s, op, t)
        if type.signed and op in ('+', '-', '*'):
            return '((int32_t)((uint32_t)%s %s (uint32_t)%s))' % (s, op, t)
        return '(%s %s %s)' % (s, op, t)

    def shift(self, op, a, b, coord):
        type = promote(a.type)
        cut = self.shift_cut
        a = self.convert(a, type)
        count_type = promote(b.type)
        b = self.convert(b, count_type)
        if cut and a.const is None:
            a.unsure = a.unsure or 'a shift whose result is cut to 8 bits'
        keep = a.keep or b.keep
        value = None
        if a.const is not None and b.const is not None:
            value = fold(op, type, a.const, b.const)
            if not keep:
                return self.literal(type, value).effects_from(a, b)
        host = type.host
        if b.const is not None and 0 <= b.const < type.bits:
            if op == '<<':
                build = lambda s, t: '((%s)((uint32_t)%s << %s))' % (host, s, t)
            elif type.rank < 3:
                build = lambda s, t: '((%s)(%s >> %s))' % (host, s, t)
            else:
                build = lambda s, t: '(%s >> %s)' % (s, t)
            a = self.exact(a) if type.rank == 3 else a
        else:
            name = 'lower_%s%d' % ('shl' if op == '<<' else 'sar' if type.signed else 'shr', type.bits)
            if op == '<<' and type.signed:
                build = lambda s, t: '((%s)%s(%s, (uint16_t)%s))' % (host, name, '(uint%d_t)%s' % (type.bits, s), t)
            else:
                build = lambda s, t: '%s(%s, (uint16_t)%s)' % (name, s, t)
            if b.const is not None:
                self.note(coord, 'shift by the constant %d, the width or more' % b.const)
        y = X(self.ordered(a, b, coord, op, build), type, atom=True, exact=True, const=value)
        y.keep = keep
        return self.weigh(y.effects_from(a, b), a, b, op, type)

    def pointer_binary(self, op, a, b, coord):
        pa, pb = isinstance(a.type, Pointer), isinstance(b.type, Pointer)
        if op in COMPARISONS:
            if pa and pb:
                if not same(a.type, b.type):
                    b = self.convert(b, a.type)
            elif pa:
                b = self.convert(b, a.type, coord)
            else:
                a = self.convert(a, b.type, coord)
            if op in ('<', '>', '<=', '>='):
                self.site('pointers compared with ' + op, coord,
                          'DOS compares the offsets only: %s %s %s' % (a.text, op, b.text))
            y = X(self.ordered(a, b, coord, op, lambda s, t: '(%s %s %s)' % (s, op, t)), INT, atom=True, exact=True)
            return self.weigh(y.effects_from(a, b), a, b)
        if op == '-' and pa and pb:
            # In the large model the difference is a long: the offsets are
            # subtracted as 17-bit numbers and divided by the size.
            if isinstance(a.type.target, Void) or isinstance(b.type.target, Void):
                raise LowerError('difference of pointers to void')
            if dos_size_or_none(a.type.target) != dos_size_or_none(b.type.target):
                raise LowerError('difference of pointers to objects of different size')
            if not same(a.type, b.type):
                b = self.convert(b, a.type)
            y = X(self.ordered(a, b, coord, op, lambda s, t: '((int32_t)(%s - %s))' % (s, t)), LONG, atom=True,
                  exact=True)
            y.effects_from(a, b)
            self.weigh(y, a, b)
            y.heavy = True
            y.label = max(1, y.label)
            y.unsure = y.unsure or 'a difference of pointers'
            return y
        if op == '+' and (pa != pb) or op == '-' and pa and not pb:
            pointer, index = (a, b) if pa else (b, a)
            if isinstance(pointer.type.target, (Void, Function)):
                raise LowerError('arithmetic on a pointer to void or to a function')
            index = self.index_value(index, coord, pointer)
            index = self.reach_step(op, pointer, index, coord)
            if pa:
                text = self.ordered(pointer, index, coord, 'pointer ' + op, lambda s, t: '(%s %s %s)' % (s, op, t))
            else:
                text = self.ordered(index, pointer, coord, 'pointer ' + op, lambda s, t: '(%s %s %s)' % (s, op, t))
            y = X(text, pointer.type, atom=True, exact=True)
            reach = pointer.reach
            if reach is not None:
                step = dos_size_or_none(pointer.type.target)
                if reach.recast and reach.type is not None and has_pointer(reach.type) and index.const != 0:
                    self.reach_site('record with a pointer read as another type', coord, reach,
                                    'its members lie elsewhere on the host: %d bytes in DOS, %s on the host'
                                    % (reach.size, reach.host_size))
                if index.const is not None and reach.offset is not None and step:
                    y.reach = reach.moved(index.const if op == '+' else -index.const, pointer.type.target)
                    if y.reach.offset < 0 or reach.size is not None and y.reach.offset > reach.size:
                        self.reach_site('pointer arithmetic that leaves the object', coord, reach,
                                        'to %+d bytes from its start' % y.reach.offset)
                else:
                    y.reach = reach.moved(None, pointer.type.target)
            return self.weigh(y.effects_from(a, b), pointer, index)
        raise LowerError('%s of a pointer' % op)

    def reach_step(self, op, pointer, index, coord):
        """The number added to or taken from a pointer, wrapped for the
        run-time check where it is not a constant: the result may stand
        anywhere in the object or just behind it."""
        if index.const is not None:
            return index
        reach = pointer.reach
        step = host_size_or_none(pointer.type.target)
        if reach is None or reach.how == 'pointer' or reach.host_left() is None or not step:
            return self.reach_check(pointer, index, 'TO' if op == '+' else 'BACK', coord)
        room = reach.host_left() if op == '+' else reach.host_offset
        return self.bound(index, room // step + 1)

    def index_value(self, index, coord, pointer):
        """The number added to a pointer. DOS adds it, times the size, to
        the 16-bit offset, which wraps; the host adds the number as it
        is: a long as a signed 32-bit number, an unsigned as unsigned."""
        if not isinstance(index.type, Int):
            raise LowerError('a pointer is added to something that is not a number')
        if index.wide:
            raise LowerError('a pointer is added to a pointer held in a long')
        type = promote(index.type)
        if index.type.name == 'char' and index.const is None:
            index = self.widened(X('(int16_t)' + paren(index), INT, exact=True).effects_from(index), CHAR, INT)
        index = self.convert(index, type)
        if type.rank == 3 and index.const is None:
            self.site('pointer plus long', coord, 'DOS uses the low 16 bits: %s with %s' % (pointer.text, index.text))
        elif type.name == 'uint' and index.const is None:
            if re.search(r' - |\(-|~', index.text):
                self.site('pointer plus unsigned that may have wrapped', coord,
                          'DOS wraps the offset at 64 KiB: %s with %s' % (pointer.text, index.text))
            # Checked at run time under -DDOS_LOWER_CHECK_INDEX.
            checked = X('LOWER_INDEX(%s)' % self.exact(index).text, type, atom=True, exact=True)
            checked.effects_from(index)
            checked.heavy, checked.label, checked.clabel = index.heavy, index.label, index.clabel
            index = checked
        return index

    def wide_binary(self, op, a, b, coord):
        """Arithmetic on a pointer that was cast to long: in intptr_t."""
        if op in ('+', '-') and not (isinstance(a.type, Pointer) or isinstance(b.type, Pointer)):
            if a.wide and b.wide and op == '-':
                type = common(a.type, b.type)
                y = X('((%s)(%s - %s))' % (type.host, paren(a), paren(b)), type, atom=True, exact=True)
                self.site('difference of two pointers cast to long', coord, y.text)
                return y.effects_from(a, b)
            if a.wide != b.wide and (op == '+' or a.wide):
                other = b if a.wide else a
                other = self.convert(other, promote(other.type))
                s, t = (paren(a), '(intptr_t)' + paren(other)) if a.wide else ('(intptr_t)' + paren(other), paren(b))
                y = X('(%s %s %s)' % (s, op, t), LONG if common(a.type, b.type).signed else ULONG, atom=True)
                y.wide = True
                y.pointer_of = y.text
                self.site('arithmetic on a pointer cast to long', coord, y.text)
                return y.effects_from(a, b)
        if op in COMPARISONS and a.wide and b.wide:
            y = X('(%s %s %s)' % (paren(a), op, paren(b)), INT, atom=True, exact=True)
            self.site('comparison of two pointers cast to long', coord, y.text)
            return y.effects_from(a, b)
        if op in ('==', '!=') and (a.zero or b.zero):
            wide = a if a.wide else b
            y = X('(%s %s 0)' % (paren(wide), op), INT, atom=True, exact=True)
            return y.effects_from(a, b)
        if op == '>>' and a.wide and b.const == 16:
            y = X('dos_fp_seg((void *)%s)' % paren(a), promote(a.type), atom=True)
            y = self.convert(X(y.text, UINT, atom=True, exact=True), promote(a.type))
            self.site('segment of a pointer', coord, 'dos_fp_seg: ' + a.text)
            y.calls += 1
            return y.effects_from(a, b)
        a = self.narrow_wide(a, a.type, coord) if a.wide else a
        b = self.narrow_wide(b, b.type, coord) if b.wide else b
        return self.binary(op, a, b, coord)

    def x_TernaryOp(self, node):
        c = self.value(node.cond)
        a, b = self.value(node.iftrue), self.value(node.iffalse)
        if not c.type.is_scalar():
            raise LowerError('?: on a record')
        ta, tb = a.type, b.type
        if a.wide or b.wide:
            a = self.narrow_wide(a, a.type, node.coord) if a.wide else a
            b = self.narrow_wide(b, b.type, node.coord) if b.wide else b
        if isinstance(ta, Int) and isinstance(tb, Int):
            type = common(ta, tb)
            if ta.rank == 1 and tb.rank == 1 and 'no-bytes' not in Rules.wrong:
                # Two 8-bit arms are not promoted (see byte_binary).
                type = UCHAR if ta.signed != tb.signed else (CHAR if ta.signed else UCHAR)
            a, b = self.convert(a, type), self.convert(b, type)
            if c.const is not None and a.const is not None and b.const is not None and not (c.keep or a.keep or b.keep):
                return self.literal(type, a.const if c.const else b.const)
            if type.name == 'ulong':
                a, b = self.exact(a), self.exact(b)
            y = X('(%s ? %s : %s)' % (paren(c), paren(a), paren(b)), type, atom=True, exact=type.rank == 3)
            if c.const is not None and a.const is not None and b.const is not None:
                y.const = a.const if c.const else b.const
                y.keep = True
        elif isinstance(ta, Pointer) or isinstance(tb, Pointer):
            if isinstance(ta, Pointer) and isinstance(tb, Pointer):
                type = tb if isinstance(tb.target, Void) else ta
            else:
                type = ta if isinstance(ta, Pointer) else tb
            a, b = self.convert(a, type, node.coord), self.convert(b, type, node.coord)
            y = X('(%s ? %s : %s)' % (paren(c), paren(a), paren(b)), type, atom=True, exact=True)
        elif isinstance(ta, Void) or isinstance(tb, Void):
            if not isinstance(ta, Void):
                a = self.convert(a, Void())
            if not isinstance(tb, Void):
                b = self.convert(b, Void())
            y = X('(%s ? %s : %s)' % (paren(c), paren(a), paren(b)), Void(), atom=True)
        elif isinstance(ta, Record) and isinstance(tb, Record) and ta.definition is tb.definition:
            y = X('(%s ? %s : %s)' % (paren(c), paren(a), paren(b)), ta, atom=True)
        else:
            raise LowerError('?: of operands that do not go together')
        y.effects_from(c, a, b)
        if y.heavy:
            y.label = sethi_ullman(c.label, max(a.label, b.label))
        if y.clabel:
            y.clabel = sethi_ullman(c.clabel, max(a.clabel, b.clabel))
        return y

    def x_ExprList(self, node):
        parts = [self.value(e) for e in node.exprs]
        last = parts[-1]
        y = X('(%s)' % ', '.join(p.text for p in parts), last.type, atom=True, exact=last.exact)
        y.wide, y.pointer_of = last.wide, last.pointer_of
        y.effects_from(*parts)
        for part in parts[1:]:
            self.weigh(y, parts[0], part)
            break
        return y

    def x_StructRef(self, node):
        if node.type == '->':
            base = self.value(node.name)
            if not isinstance(base.type, Pointer) or not isinstance(base.type.target, Record):
                raise LowerError('-> on something that is not a pointer to a record')
            record = base.type.target
        else:
            base = self.expression(node.name)
            if not isinstance(base.type, Record):
                raise LowerError('. on something that is not a record')
            record = base.type
        definition = record.definition
        if definition.fields is None:
            raise LowerError('member of the incomplete ' + definition.describe())
        field = definition.field(node.field.name)
        if field is None:
            raise LowerError('%s has no member %s' % (definition.describe(), node.field.name))
        y = X('%s%s%s' % (paren(base), node.type, field.name), field.type, atom=True,
              lvalue=node.type == '->' or base.lvalue)
        y.bits = field.width
        y.effects_from(base)
        if node.type == '->':
            y.a_rmem, y.a_rloc = base.rmem, base.rloc
            y.rmem = True
        else:
            y.a_rmem, y.a_rloc = base.a_rmem, base.a_rloc
            y.root = base.root
        return y

    def x_ArrayRef(self, node):
        a, b = self.expression(node.name), self.expression(node.subscript)
        if isinstance(b.type, (Array, Pointer)) and isinstance(a.type, Int):
            a, b = b, a
        root = a.root if isinstance(a.type, Array) and a.lvalue else None
        base = self.rvalue(a, node.coord) if not (isinstance(a.type, Array) and a.lvalue) else a
        index = self.rvalue(b, node.coord)
        if isinstance(a.type, Array):
            element = a.type.element
        elif isinstance(base.type, Pointer):
            element = base.type.target
        else:
            raise LowerError('[] on something that is not an array or a pointer')
        if isinstance(element, (Void, Function)):
            raise LowerError('[] on a pointer to void or to a function')
        index = self.index_value(index, node.coord, base)
        index = self.reach_index(a, base, index, element, node)
        text = '%s[%s]' % (paren(base), index.text)
        # An array that is an object is not read to find its element: only
        # what finds the array itself can meet the index.
        reason = self.meet(self.address_effects(a) if isinstance(a.type, Array) and a.lvalue else base, index,
                           '[]', node.coord)
        if reason:
            # a[b] is *(a + b): the operands as those of a binary operator.
            array = isinstance(a.type, Array)
            model = {'left': 'base', 'right': 'index', None: None}[self.first_operand(base, index, '[]')]
            first, said = self.decided('[]', node.coord, model, ('base', 'index'))
            if said is None and first is None:
                first = 'index' if array else 'base'
                said = OPEN_ORDER % ('index' if array else 'pointer', self.open_reason(base, index))
            elif said is None:
                said = 'pointer first' if first == 'base' else 'index first'
            if first == 'base' and array and isinstance(element, Array):
                self.order_site('[]', node.coord, reason,
                                'order left to the host compiler: the array of arrays comes first, '
                                'and that is not written')
            elif first == 'base':
                # An array as the base: the address of its first element.
                temp = self.temp(Pointer(element) if array else base.type)
                text = '(*(%s = %s, &%s[%s]))' % (temp, base.text, temp, index.text)
                self.order_site('[]', node.coord, reason, said)
            else:
                temp = self.temp(index.type)
                text = '(*(%s = %s, &%s[%s]))' % (temp, index.text, paren(base), temp)
                self.order_site('[]', node.coord, reason, said)
        y = X(text, element, atom=True, lvalue=True)
        # Where the element lies, for & of it.
        step = dos_size_or_none(element)
        if isinstance(a.type, Array) and a.lvalue:
            y.reach = Reach(a.text, a.type, 'array').moved(index.const, element)
        elif base.reach is not None:
            y.reach = base.reach.moved(index.const, element)
        y.effects_from(base, index)
        self.weigh(y, base, index)
        if isinstance(a.type, Array) and a.lvalue:
            y.a_rmem, y.a_rloc = a.a_rmem or index.rmem, a.a_rloc | index.rloc
        else:
            y.a_rmem, y.a_rloc = base.rmem or index.rmem, base.rloc | index.rloc
        if root is not None:
            y.root = root
            if root.memory:
                y.rmem = True
            else:
                y.rloc = y.rloc | frozenset([root.name])
        else:
            y.rmem = True
        return y

    def x_Assignment(self, node):
        op = node.op
        target = self.expression(node.lvalue)
        if not target.lvalue:
            raise LowerError('assignment to something that is not an object')
        if isinstance(target.type, Array):
            raise LowerError('assignment to an array')
        type = target.type
        self.field_value(node, target)
        source = self.byte_value(node.rvalue, type if op == '=' and target.bits is None else None)
        if op == '=':
            self.keep_reach(target.root if target.text == getattr(target.root, 'emit', None) else None, source)
        if op == '=':
            value = self.convert(source, type, node.coord)
            if value.wide:
                value = self.narrow_wide(value, type, node.coord)
            if target.bits is not None and value.const is not None and not value.keep:
                # The constant as the field will hold it.
                cut = value.const & ((1 << target.bits) - 1)
                if type.signed and cut >> (target.bits - 1):
                    cut -= 1 << target.bits
                value = self.literal(type, cut).effects_from(value)
            place = self.address_effects(target)
            reason = self.meet(place, value, '=', node.coord)
            text = '%s = %s' % (target.text, value.text)
            if value.stepped and reason is None and self.same_object(target, value):
                # i = i++ + 1: Borland adds the one after the assignment.
                first, said = self.decided('=', node.coord, None, ('value', 'target'))
                if first == 'target' and not target.bits:
                    temp = self.temp(Pointer(type))
                    text = '%s = &%s, *%s = %s' % (temp, paren(target), temp, value.text)
                else:
                    temp = self.temp(type)
                    text = '%s = %s, %s = %s' % (temp, value.text, target.text, temp)
                self.order_site('=', node.coord, 'the value changes what is assigned to', said or OPEN_ORDER % (
                    'value', 'Borland changes it after the assignment in the one case tried'))
            if reason is not None:
                first, said = self.decided('=', node.coord, default_assign_order(place, value), ('value', 'target'))
                if first is None:
                    first, said = 'value', OPEN_ORDER % ('value', self.open_reason(place, value))
                if first == 'value':
                    temp = self.temp(type)
                    text = '%s = %s, %s = %s' % (temp, value.text, target.text, temp)
                    self.order_site('=', node.coord, reason, said or 'value first')
                elif not target.bits:
                    temp = self.temp(Pointer(type))
                    text = '%s = &%s, *%s = %s' % (temp, paren(target), temp, value.text)
                    self.order_site('=', node.coord, reason, said or 'target first')
                else:
                    self.order_site('=', node.coord, reason,
                                    'order left to the host compiler: the bit-field comes first, and it has no address')
            y = X('(%s)' % text, type, atom=True, exact=target.bits is None)
            y.effects_from(target, value)
            y.rmem = place.rmem or value.rmem
            y.rloc = place.rloc | value.rloc
            y.inner = True
            self.written(y, target)
            return y
        binary = op[:-1]
        if isinstance(type, Pointer):
            if binary not in ('+', '-'):
                raise LowerError('%s on a pointer' % op)
            index = self.index_value(source, node.coord, target)
            reason = self.meet(target, index, op, node.coord)
            text = '%s %s %s' % (target.text, op, index.text)
            if reason:
                first, said = self.decided(op, node.coord, default_assign_order(
                    self.address_effects(target), index, True), ('value', 'target'))
                if first == 'target':
                    raise LowerError('%s on a pointer with the target first is not written' % op)
                temp = self.temp(index.type)
                text = '%s = %s, %s %s %s' % (temp, index.text, target.text, op, temp)
                if first == 'value':
                    self.order_site(op, node.coord, reason, said or 'value first')
                else:
                    self.order_site(op, node.coord, reason,
                                    OPEN_ORDER % ('value', self.open_reason(target, index)))
            y = X('(%s)' % text, type, atom=True, exact=True)
            y.effects_from(target, index)
            y.inner = y.stepped = True
            self.written(y, target)
            return y
        if not isinstance(type, Int):
            raise LowerError('%s on a record' % op)
        # The place is found once; it is read after the value is known.
        place = self.address_effects(target)
        whole = X(target.text, type)
        whole.effects_from(target)
        reason = self.meet(whole, source, op, node.coord)
        before = []
        if reason is not None:
            weighed = source
            if isinstance(source.type, Int) and not source.wide:
                weighed = self.convert(source, promote(common(type, source.type)))
            first, said = self.decided(op, node.coord, default_assign_order(place, weighed, True),
                                       ('value', 'target'))
            if first == 'target' and target.bits is not None:
                self.order_site(op, node.coord, reason,
                                'order left to the host compiler: the bit-field comes first, and it has no address')
                first = False
            elif first is None:
                self.order_site(op, node.coord, reason, OPEN_ORDER % ('value', self.open_reason(place, weighed)))
                first = 'value'
            else:
                self.order_site(op, node.coord, reason, said or first + ' first')
            hoisted = None
            if first:
                hoisted = self.temp(source.type if not source.wide else self.intptr())
                held = X(hoisted, source.type, atom=True, exact=source.exact)
                held.wide, held.pointer_of = source.wide, source.pointer_of
            if first == 'value':
                before.append('%s = %s' % (hoisted, source.text))
                source = held
            elif first == 'target':
                pointer = self.temp(Pointer(type))
                before.append('%s = &%s' % (pointer, paren(target)))
                before.append('%s = %s' % (hoisted, source.text))
                source = held
                stable = '(*%s)' % pointer
        if not before or first == 'value':
            prefix, stable = self.stable(target)
            if prefix:
                before.append(prefix)
        current = X(stable, type, atom=True, exact=target.bits is None)
        if target.root is not None and target.root.name in self.service_reads and target.root.level == 0:
            current.text = '(host_service(), %s)' % stable
        if binary in ('/', '%') and type.name == 'uchar' and source.type.rank == 1 and source.type.signed \
                and 'no-bytes' not in Rules.wrong:
            # unsigned char /= char: an unsigned division in 8 bits
            # (tests/native/lower: ARITH6).
            source = self.convert(source, UCHAR)
        if not before and reason is None:
            current.effects_from(target)
        result = self.binary(binary, current, source, node.coord)
        value = self.convert(result, type, node.coord)
        text = ', '.join(before + ['%s = %s' % (stable, value.text)])
        y = X('(%s)' % text, type, atom=True, exact=target.bits is None)
        y.effects_from(target, source)
        y.inner = y.stepped = True
        self.written(y, target)
        return y

    def same_object(self, target, value):
        """Whether the value may write the object that target names."""
        root = target.root
        if root is not None and not root.memory:
            return root.name in value.wloc
        return value.wmem

    def address_effects(self, target):
        """The effects of evaluating where an lvalue is, without the read
        of the object itself."""
        y = X(target.text, target.type)
        y.effects_from(target)
        y.rmem, y.rloc = target.a_rmem, target.a_rloc
        return y

    def x_FuncCall(self, node):
        coord = node.coord
        arguments = node.args.exprs if node.args is not None else []
        name = node.name.name if isinstance(node.name, c_ast.ID) else None
        if name == '__dos_asm':
            raise LowerError('inline assembly')
        if name in ('__dos_va_start', '__dos_va_arg', '__dos_va_end'):
            return self.variable_arguments(name, arguments, coord)
        symbol = self.scope.find(name) if name else None
        if name and symbol is None:
            raise LowerError('%s is called without a declaration' % name)
        if symbol is not None and symbol.library and name in self.hardware:
            raise LowerError('hardware or DOS access: ' + name)
        callee = self.value(node.name)
        type = callee.type
        if isinstance(type, Pointer) and isinstance(type.target, Function):
            type = type.target
        if not isinstance(type, Function):
            raise LowerError('call of something that is not a function')
        if symbol is not None and symbol.library and name in FAR_POINTER:
            self.site('far pointer macro ' + name, coord, FAR_POINTER[name])
        if symbol is not None and symbol.library and name == 'peek':
            self.site('segment access', coord, name)
        values = []
        fixed = len(type.parameters) if type.parameters is not None else 0
        if type.parameters is not None and (len(arguments) < fixed or (len(arguments) > fixed and not type.variadic)):
            raise LowerError('%s: %d arguments for %d parameters' % (name or 'call', len(arguments), fixed))
        if type.parameters is None and arguments:
            self.note(coord, 'call without a prototype: %s' % (name or callee.text))
        raw = []
        for index, argument in enumerate(arguments):
            x = self.byte_value(argument, type.parameters[index] if index < fixed else None)
            raw.append(x)
            if index < fixed:
                x = self.convert(x, type.parameters[index], argument.coord or coord)
                if x.wide:
                    x = self.narrow_wide(x, x.type, coord)
            else:
                # Default promotions; the host type is made exact, so that
                # a variadic routine finds an int for 16 bits and less, an
                # int32_t or uint32_t for a long, a pointer for a pointer.
                if isinstance(x.type, Int):
                    if x.wide:
                        self.site('pointer as a long variadic argument', coord, x.text)
                        x = self.narrow_wide(x, x.type, coord)
                    x = self.exact_argument(self.convert(x, promote(x.type)))
                elif isinstance(x.type, Record):
                    raise LowerError('a record as a variadic argument')
            values.append(x)
        if name is not None:
            self.reach_arguments(name, type, raw, values, coord)
        if symbol is not None and symbol.library and name in ('printf', 'sprintf', 'sscanf'):
            self.check_format(name, arguments, values, coord)
        texts = self.argument_order(callee, values, coord, name)
        text = '%s(%s)' % (paren(callee), ', '.join(texts[1]))
        result = type.result
        if symbol is not None and symbol.library and isinstance(result, Int):
            # The host's routine may be declared with another integer type.
            text = '(%s)%s' % (result.host, text)
            atom = False
        else:
            atom = True
        if texts[0]:
            text = '(%s, %s)' % (', '.join(texts[0]), text)
            atom = True
        y = X(text, result, atom=atom, exact=True)
        y.effects_from(callee, *values)
        y.calls += 1
        y.weight = 1
        # As heavy as its arguments make it: f(g(), h()) goes before k().
        label = clabel = 0
        for value in reversed(values):
            if value.heavy:
                label = sethi_ullman(label, value.label) if label else value.label
            if value.clabel:
                clabel = sethi_ullman(clabel, value.clabel) if clabel else value.clabel
        if callee.heavy:
            y.unsure = y.unsure or 'a call of a function found by a call or a widening'
        y.heavy = True
        y.label = max(1, label)
        y.clabel = max(1, clabel)
        return y

    def exact_argument(self, x):
        if isinstance(x.type, Int):
            if x.const is not None and not x.keep:
                if x.type.rank == 3:
                    return x
                y = X('(%s)%s' % (x.type.host, paren(x)), x.type, exact=True, const=x.const)
                return y.effects_from(x)
            return self.exact(x)
        return x

    def argument_order(self, callee, values, coord, name):
        """Borland evaluates the arguments from the last to the first.
        Where that order can be seen, every argument but the first that is
        not inert is evaluated into a temporary, last one first. Returns
        (assignments, argument texts)."""
        if 'args-left' in Rules.wrong or not values:
            return [], [v.text for v in values]
        seen = False
        for i in range(len(values)):
            for j in range(i + 1, len(values)):
                if self.meet(values[i], values[j], 'arguments', coord):
                    seen = True
        # The expression that finds the function is evaluated after the
        # arguments (order.c: fs[n(1)](n(2))).
        late = any([self.meet(callee, v, 'arguments', coord) for v in values])
        if not seen and not late:
            return [], [v.text for v in values]

        def inert(index):
            value = values[index]
            if value.effects:
                return False
            return not any(conflict(value, other) for k, other in enumerate(values + [callee]) if k != index)

        active = [i for i in range(len(values)) if not inert(i)]
        assignments, texts = [], [v.text for v in values]
        for index in reversed(active if late else active[1:]):
            value = values[index]
            temp = self.temp(value.type)
            assignments.append('%s = %s' % (temp, value.text))
            texts[index] = temp
        _order, said = self.decided('arguments', coord, 'right', ('right',))
        self.order_site('arguments', coord, 'the order of the arguments can be seen: %s' % (name or 'call'),
                        'right to left, %d temporaries%s' % (len(assignments), ', as the compiled code has it (configuration)' if said else ''))
        return assignments, texts

    def variable_arguments(self, name, arguments, coord):
        def list_of(argument):
            # &(ap)
            if not (isinstance(argument, c_ast.UnaryOp) and argument.op == '&'):
                raise LowerError('va_ macro in an unexpected form')
            x = self.expression(argument.expr)
            if not isinstance(x.type, VaList):
                raise LowerError('va_ macro on something that is not a va_list')
            return x
        ap = list_of(arguments[0])
        if name == '__dos_va_start':
            last = arguments[1]
            if not (isinstance(last, c_ast.UnaryOp) and last.op == '&' and isinstance(last.expr, c_ast.ID)):
                raise LowerError('va_start in an unexpected form')
            y = X('va_start(%s, %s)' % (ap.text, self.expression(last.expr).text), Void(), atom=True)
            y.wmem = True
            return y
        if name == '__dos_va_end':
            y = X('va_end(%s)' % ap.text, Void(), atom=True)
            y.wmem = True
            return y
        raise LowerError('va_arg in an unexpected form')

    def va_arg(self, node):
        """*(type *)__dos_va_arg(&ap, sizeof(type)): the host's va_arg with
        the promoted type (a variadic argument arrives as the host's int
        when it is 16 bits or less), converted to the type asked for."""
        call = node.expr.expr
        ap = self.expression(call.args.exprs[0].expr)
        type = self.type_of(node.expr.to_type).target
        if isinstance(type, Int):
            if type.rank < 3:
                if type.rank == 1:
                    self.note(node.coord, 'va_arg of a character type: Borland reads a word')
                text = '(%s)va_arg(%s, int)' % (type.host, ap.text)
            else:
                text = 'va_arg(%s, %s)' % (ap.text, type.host)
        elif isinstance(type, Pointer):
            text = 'va_arg(%s, %s)' % (ap.text, self.declare(type))
        else:
            raise LowerError('va_arg of a record')
        y = X(text, type, atom=not text.startswith('('), exact=True)
        y.wmem = True
        y.rmem = True
        return y

    def check_format(self, name, arguments, values, coord):
        """Compares the conversions of a constant format with the Borland
        types of the arguments: a long where a word is read, or the
        reverse, shifts what follows in DOS and cannot do so on the host."""
        index = 0 if name == 'printf' else 1
        if index >= len(arguments):
            return
        node = arguments[index]
        while isinstance(node, c_ast.Cast):
            node = node.expr
        if not (isinstance(node, c_ast.Constant) and node.type == 'string'):
            self.report['format_sites'].append(dict(self.where(coord), kind='format is not a constant', detail=name))
            return
        data = b''.join(literal_bytes(part[1:-1]) for part in re.findall(r'"(?:[^"\\]|\\.)*"', node.value))
        text = data.decode('latin-1')
        given = values[index + 1:]
        position = 0
        for match in re.finditer(r'%([-+ #0]*)(\*|\d+)?(?:\.(\*|\d+))?([hlLFN]*)([a-zA-Z%\[])', text):
            flags, width, precision, size, letter = match.groups()
            if letter == '%':
                continue
            needs = []
            if width == '*':
                needs.append('int')
            if precision == '*':
                needs.append('int')
            if name == 'sscanf':
                needs.append('pointer')
            elif letter in 'diuoxXc':
                needs.append('long' if 'l' in size else 'int')
            elif letter in 'sp' or letter == 'n':
                needs.append('pointer')
            else:
                needs.append('other')
            for need in needs:
                if position >= len(given):
                    self.report['format_sites'].append(dict(self.where(coord), kind='format has more conversions than arguments',
                                                            detail='%s: %s' % (name, match.group())))
                    return
                x = given[position]
                position += 1
                have = ('pointer' if isinstance(x.type, (Pointer, Array)) else
                        'long' if isinstance(x.type, Int) and x.type.rank == 3 else 'int')
                if need != have:
                    self.report['format_sites'].append(dict(
                        self.where(coord), kind='format and argument differ',
                        detail='%s: %s reads %s, argument %d is %s: %s'
                               % (name, match.group(), need, position, have, x.text)))
        if position < len(given):
            self.report['format_sites'].append(dict(self.where(coord), kind='more arguments than conversions',
                                                    detail='%s: %d given, %d read' % (name, len(given), position)))

    # -------------------------------------------------------- statements

    def condition(self, node):
        x = self.value(node)
        if not x.type.is_scalar():
            raise LowerError('a record as a condition')
        if x.wide:
            return '%s != 0' % paren(x)
        return strip(x.text)

    def statement(self, node, indent):
        self.current_coord = node.coord or self.current_coord
        if isinstance(node, c_ast.Compound):
            self.put(node.coord, indent + '{')
            self.block(node, indent + '    ')
            self.emit(indent + '}')
            self.advance('')
            self.line_number = None
            return
        if isinstance(node, c_ast.Decl):
            self.local_declaration(node, indent)
            return
        if isinstance(node, c_ast.DeclList):
            for decl in node.decls:
                self.local_declaration(decl, indent)
            return
        if isinstance(node, c_ast.If):
            self.put(node.coord, '%sif (%s)' % (indent, self.condition(node.cond)))
            self.body(node.iftrue, indent)
            if node.iffalse is not None:
                self.line_number = None
                self.put(node.iffalse.coord, indent + 'else')
                self.body(node.iffalse, indent)
            return
        if isinstance(node, c_ast.While):
            self.put(node.coord, '%swhile (%s)' % (indent, self.condition(node.cond)))
            self.body(node.stmt, indent)
            return
        if isinstance(node, c_ast.DoWhile):
            self.put(node.coord, indent + 'do')
            self.body(node.stmt, indent)
            self.line_number = None
            self.put(node.cond.coord, '%swhile (%s);' % (indent, self.condition(node.cond)))
            return
        if isinstance(node, c_ast.For):
            if isinstance(node.init, (c_ast.DeclList, c_ast.Decl)):
                raise LowerError('declaration in a for statement')
            init = strip(self.discarded(node.init).text) if node.init is not None else ''
            counter, inside, ending = self.for_range(node)
            saved = self.loop_bounds.get(counter)
            if counter is not None:
                # What the condition itself indexes is read once more,
                # with the value that ends the loop, unless the test of
                # the counter stands in front of it.
                self.loop_bounds[counter] = ending
            cond = self.condition(node.cond) if node.cond is not None else ''
            step = strip(self.discarded(node.next).text) if node.next is not None else ''
            self.put(node.coord, '%sfor (%s; %s; %s)' % (indent, init, cond, step))
            if counter is not None:
                self.loop_bounds[counter] = inside
            self.body(node.stmt, indent)
            if counter is not None:
                if saved is None:
                    del self.loop_bounds[counter]
                else:
                    self.loop_bounds[counter] = saved
            return
        if isinstance(node, c_ast.Switch):
            x = self.value(node.cond)
            if not isinstance(x.type, Int):
                raise LowerError('switch on something that is not a number')
            if x.wide:
                x = self.narrow_wide(x, x.type, node.coord)
            type = promote(x.type)
            x = self.exact(self.convert(x, type))
            self.switch_types.append(type)
            self.put(node.coord, '%sswitch (%s)' % (indent, strip(x.text)))
            self.body(node.stmt, indent)
            self.switch_types.pop()
            return
        if isinstance(node, c_ast.Case):
            x = self.value(node.expr)
            if x.const is None or not self.switch_types:
                raise LowerError('case label is not a constant')
            type = self.switch_types[-1]
            label = self.convert(x, type)
            if x.keep:
                text = label.text
            elif label.const == x.const and re.fullmatch(r'[A-Za-z_]\w*', x.text):
                text = x.text
            else:
                text = host_literal(type, label.const)
            self.put(node.coord, '%scase %s:' % (indent[:-4], text))
            for statement in node.stmts or []:
                self.statement(statement, indent)
            return
        if isinstance(node, c_ast.Default):
            self.put(node.coord, indent[:-4] + 'default:')
            for statement in node.stmts or []:
                self.statement(statement, indent)
            return
        if isinstance(node, c_ast.Break):
            self.put(node.coord, indent + 'break;')
            return
        if isinstance(node, c_ast.Continue):
            self.put(node.coord, indent + 'continue;')
            return
        if isinstance(node, c_ast.Return):
            result = self.function.symbol.type.result
            if node.expr is None:
                if isinstance(result, Void):
                    self.put(node.coord, indent + 'return;')
                else:
                    self.put(node.coord, indent + 'return %s;' % self.no_value(node.coord, 'returns without a value'))
                return
            x = self.byte_value(node.expr, result)
            if isinstance(result, Void):
                raise LowerError('return of a value from a void function')
            x = self.convert(x, result, node.coord)
            if x.wide:
                x = self.narrow_wide(x, x.type, node.coord)
            self.put(node.coord, '%sreturn %s;' % (indent, strip(x.text)))
            return
        if isinstance(node, c_ast.Goto):
            self.put(node.coord, '%sgoto %s;' % (indent, node.name))
            return
        if isinstance(node, c_ast.Label):
            self.put(node.coord, '%s%s:' % (indent[:-4], node.name))
            if node.stmt is None or isinstance(node.stmt, c_ast.EmptyStatement):
                self.emit(indent + ';')
                self.advance('')
            else:
                self.statement(node.stmt, indent)
            return
        if isinstance(node, c_ast.EmptyStatement):
            self.put(node.coord, indent + ';')
            return
        if isinstance(node, c_ast.Pragma):
            return
        x = self.discarded(node)
        self.put(node.coord, '%s%s;' % (indent, strip(x.text)))

    def discarded(self, node):
        """The lowered expression whose value is not used."""
        self.unused = set([id(node)])
        if isinstance(node, c_ast.ExprList):
            self.unused.update(id(e) for e in node.exprs)
        x = self.value(node)
        self.unused = set()
        return x

    def field_value(self, node, target):
        """Refuses the value of a write to a signed bit-field. Borland's
        value there is not the field's: the constant cut to the width
        without its sign for a constant, 0 for anything else that was
        tried. The source has no
        signed bit-field."""
        if target.bits is not None and target.type.signed and id(node) not in self.unused:
            raise LowerError('the value of a write to a signed bit-field is used')

    def body(self, node, indent):
        """The statement under an if, a loop or a switch."""
        if isinstance(node, c_ast.Compound):
            self.emit(indent + '{')
            self.advance('')
            self.block(node, indent + '    ')
            self.line_number = None
            self.emit(indent + '}')
        else:
            self.emit(indent + '{')
            self.advance('')
            self.statement(node, indent + '    ')
            self.line_number = None
            self.emit(indent + '}')

    def block(self, node, indent):
        saved = self.scope
        self.scope = Scope(saved)
        try:
            for item in node.block_items or []:
                self.statement(item, indent)
        finally:
            self.scope = saved

    # ------------------------------------------------------ declarations

    def initializer(self, type, node, coord):
        """Host text of an initializer for an object of the type. Returns
        (text, type): the type has its length when the initializer gave
        it."""
        if isinstance(node, c_ast.InitList):
            if isinstance(type, Int) or isinstance(type, Pointer):
                if len(node.exprs) != 1:
                    raise LowerError('a list initializes a number')
                return self.initializer(type, node.exprs[0], coord)
            items = list(node.exprs)
            text, type = self.aggregate(type, items, coord, top=True)
            if items:
                raise LowerError('too many initializers')
            return text, type
        if isinstance(type, Array):
            if isinstance(node, c_ast.Constant) and node.type == 'string' and isinstance(type.element, Int) \
                    and type.element.bits == 8:
                x = self.expression(node)
                count = x.type.length
                if type.length is None:
                    type = Array(type.element, count)
                elif count - 1 > type.length:
                    raise LowerError('string too long for the array')
                return x.text, type
            raise LowerError('an array is initialized by an expression')
        x = self.value(node)
        x = self.convert(x, type, coord)
        if x.wide:
            x = self.narrow_wide(x, x.type, coord)
        return strip(x.text), type

    def aggregate(self, type, items, coord, top=False):
        """Takes from the list of initializers what an array or a record
        needs, with the braces that C allows to be left out."""
        if isinstance(type, Array):
            element = type.element
            if items and isinstance(items[0], c_ast.Constant) and items[0].type == 'string' \
                    and isinstance(element, Int) and element.bits == 8 and not top:
                return self.initializer(type, items.pop(0), coord)
            texts = []
            limit = type.length
            while items and (limit is None or len(texts) < limit):
                texts.append(self.element(element, items, coord))
            if type.length is None:
                type = Array(element, len(texts))
            return '{ %s }' % ', '.join(texts) if texts else '{ 0 }', type
        if isinstance(type, Record):
            definition = type.definition
            if definition.fields is None:
                raise LowerError('initializer for the incomplete ' + definition.describe())
            texts = []
            for field in definition.fields:
                if not items:
                    break
                if field.name is None:
                    continue
                texts.append(self.element(field.type, items, coord))
                if definition.union:
                    break
            return '{ %s }' % ', '.join(texts) if texts else '{ 0 }', type
        raise LowerError('a list initializes something that is not an array or a record')

    def element(self, type, items, coord):
        item = items[0]
        if isinstance(item, c_ast.NamedInitializer):
            raise LowerError('designated initializer')
        if isinstance(item, c_ast.InitList):
            items.pop(0)
            return self.initializer(type, item, coord)[0]
        if isinstance(type, (Array, Record)):
            if isinstance(type, Record):
                # A record may be initialized by an expression of its type.
                saved = (self.report['pointer_sites'][:], self.report['order_sites'][:], dict(self.report['library']))
                try:
                    x = self.value(item)
                except LowerError:
                    x = None
                if x is not None and isinstance(x.type, Record) and x.type.definition is type.definition:
                    items.pop(0)
                    return x.text
                self.report['pointer_sites'], self.report['order_sites'], self.report['library'] = saved
            return self.aggregate(type, items, coord)[0]
        items.pop(0)
        return self.initializer(type, item, coord)[0]

    def local_declaration(self, node, indent):
        self.current_coord = node.coord
        type = self.type_of(node.type)
        self.flush_pending(node.coord, indent)
        if node.name is None:
            return
        storage = (node.storage or [None])[0]
        if 'typedef' in (node.storage or []):
            raise LowerError('typedef inside a function')
        if isinstance(type, Function) or storage == 'extern':
            outer = self.scope.find(node.name)
            symbol = Symbol(node.name, type, 'function' if isinstance(type, Function) else 'var', 'extern',
                            0, node.coord)
            if outer is not None and outer.level == 0:
                symbol = outer
            else:
                symbol.emit = self.host_name(node.name)
            self.scope.symbols[node.name] = symbol
            self.put(node.coord, '%sextern %s;' % (indent, self.declare(type, symbol.emit)))
            return
        symbol = Symbol(node.name, type, 'var', storage, self.scope.level, node.coord)
        symbol.emit = self.host_name(node.name)
        symbol.memory = (storage == 'static' or isinstance(type, (Array, Record))
                         or node.name in self.address_taken)
        text = None
        if node.init is not None:
            # The name is in scope in its own initializer.
            self.scope.symbols[node.name] = symbol
            text, type = self.initializer(type, node.init, node.coord)
            symbol.type = type
            if isinstance(type, Pointer) and node.name in self.set_once and without_effect(node.init):
                # Valued a second time for where the pointer comes from;
                # nothing of that is reported.
                saved = {key: copy.copy(value) for key, value in self.report.items() if key != 'functions'}
                try:
                    self.keep_reach(symbol, self.value(node.init))
                except LowerError:
                    pass
                self.report.update(saved)
        self.scope.symbols[node.name] = symbol
        prefix = 'static ' if storage == 'static' else ''
        declaration = indent + prefix + self.declare(type, symbol.emit)
        if text is not None:
            declaration += ' = ' + text
        self.put(node.coord, declaration + ';')

    def external(self, node):
        """One declaration or definition at file scope."""
        self.current_coord = node.coord
        if isinstance(node, c_ast.Pragma):
            return
        if isinstance(node, c_ast.FuncDef):
            self.function_definition(node)
            return
        if isinstance(node, c_ast.Typedef):
            type = self.type_of(node.type)
            shim = self.is_shim(node.coord.file)
            self.name_anonymous(type, node.name)
            self.flush_pending(node.coord)
            symbol = Symbol(node.name, type, 'typedef', coord=node.coord)
            symbol.library = shim
            if node.name == 'va_list' and shim:
                symbol.type = VaList()
            self.scope.symbols[node.name] = symbol
            if not shim and not node.coord.file.startswith('<') and not isinstance(type, VaList):
                self.put(node.coord, 'typedef %s;' % self.declare(type, self.host_name(node.name)))
            return
        if not isinstance(node, c_ast.Decl):
            raise LowerError('at file scope: %s' % type(node).__name__)
        type = self.type_of(node.type)
        if node.name is None:
            self.flush_pending(node.coord)
            return
        self.name_anonymous(type, node.name)
        self.flush_pending(node.coord)
        storage = (node.storage or [None])[0]
        shim = self.is_shim(node.coord.file) or node.coord.file.startswith('<')
        symbol = self.scope.symbols.get(node.name)
        is_function = isinstance(type, Function)
        if is_function and (node.coord.file, node.coord.line) in self.interrupt_lines:
            type.interrupt = True
        if symbol is None:
            symbol = Symbol(node.name, type, 'function' if is_function else 'var', storage, 0, node.coord)
            symbol.library = (shim and node.name not in self.own_names) or node.name in self.library_names
            symbol.emit = self.host_name(node.name)
            symbol.header = node.coord.file != self.source_file
            self.scope.symbols[node.name] = symbol
        else:
            if symbol.kind not in ('var', 'function'):
                raise LowerError('%s is declared as two kinds of thing' % node.name)
            if not shim and symbol.library and node.name not in self.library_names:
                symbol.library = False      # the program has its own
            if isinstance(type, Array) and type.length is None and isinstance(symbol.type, Array):
                type = symbol.type if same(type.element, symbol.type.element) else type
            if is_function and type.parameters is None and isinstance(symbol.type, Function) \
                    and symbol.type.parameters is not None:
                type = symbol.type
            if storage is None and symbol.storage == 'static':
                storage = 'static'
            symbol.type = type
            symbol.storage = storage if storage != 'extern' or symbol.storage is None else symbol.storage
        text = None
        if node.init is not None:
            text, type = self.initializer(type, node.init, node.coord)
            symbol.type = type
        if symbol.library:
            if symbol.name not in FAR_POINTER and not symbol.name.startswith('__dos_') \
                    and symbol.name not in PSEUDO_REGISTERS:
                self.library_declarations[symbol.name] = (
                    ('extern ' if not is_function else '') + self.declare(symbol.type, 'dos_' + symbol.name) + ';')
            return
        if shim:
            return
        if not is_function and storage != 'extern':
            symbol.defined = True
        prefix = ''
        if storage == 'static':
            prefix = 'static '
            if node.name in self.exported_statics:
                prefix = ''
        elif storage == 'extern':
            prefix = 'extern '
        declaration = prefix + self.declare(symbol.type, symbol.emit)
        if storage != 'static':
            self.external_declarations[node.name] = self.declare(self.nameless(symbol.type), symbol.emit)
        if text is not None:
            declaration += ' = ' + text
        self.put(node.coord, declaration + ';')

    def name_anonymous(self, type, name):
        """A record without a tag takes the name of the typedef or the
        variable it is declared with."""
        while isinstance(type, (Array, Pointer)):
            type = type.element if isinstance(type, Array) else type.target
        if isinstance(type, Record) and getattr(type.definition, 'pending_name', False):
            used = {d.name for d in self.records}
            candidate = name + '_record'
            if candidate in used:
                candidate = '%s_record_%d' % (name, type.definition.serial)
            type.definition.name = ('dos_' if type.definition.library else '') + candidate
            type.definition.pending_name = False

    def unlowerable(self, node):
        """Why a function body cannot be lowered: (reason, line) pairs."""
        reasons = []
        symbol_type = None

        class Finder(c_ast.NodeVisitor):
            def visit_FuncCall(inner, call):
                if isinstance(call.name, c_ast.ID):
                    name = call.name.name
                    if name == '__dos_asm':
                        reasons.append(('inline assembly', call.coord.line))
                    else:
                        symbol = self.scope.find(name)
                        if symbol is not None and symbol.library and name in self.hardware:
                            reasons.append(('hardware or DOS access: ' + name, call.coord.line))
                inner.generic_visit(call)

            def visit_ID(inner, identifier):
                if identifier.name in PSEUDO_REGISTERS:
                    symbol = self.scope.find(identifier.name)
                    if symbol is not None and symbol.level == 0:
                        reasons.append(('pseudo-register ' + identifier.name, identifier.coord.line))

        Finder().visit(node.body)
        return reasons

    def function_definition(self, node):
        decl = node.decl
        name = decl.name
        self.current_coord = decl.coord
        if node.param_decls:
            raise LowerError('%s: old-style parameter declarations' % name)
        type = self.type_of(decl.type)
        self.flush_pending(decl.coord)
        storage = (decl.storage or [None])[0]
        symbol = self.scope.symbols.get(name)
        if symbol is None:
            symbol = Symbol(name, type, 'function', storage, 0, decl.coord)
            symbol.emit = self.host_name(name)
            self.scope.symbols[name] = symbol
        else:
            if symbol.storage == 'static':
                storage = 'static'
            symbol.library = False
            symbol.type = type
        symbol.defined = True
        interrupt = (decl.coord.file, decl.coord.line) in self.interrupt_lines or \
            getattr(symbol.type, 'interrupt', False)
        reasons = self.unlowerable(node)
        if interrupt:
            reasons.insert(0, ('interrupt function', decl.coord.line))
        file_name = self.relative(decl.coord.file)
        omit = (self.config.get('omit') or {}).get(file_name, {})
        entry = dict(file=file_name, line=decl.coord.line, static=storage == 'static')
        self.report['functions'][name] = entry
        last = last_line(node)
        entry['lines'] = last - decl.coord.line + 1
        if reasons:
            kinds = {}
            for reason, line in reasons:
                kinds.setdefault(reason, []).append(line)
            entry['needs'] = [dict(reason=reason, lines=sorted(set(lines))) for reason, lines in kinds.items()]
        prototype = self.declare(type, symbol.emit)
        if storage != 'static':
            self.external_declarations[name] = self.declare(self.nameless(symbol.type), symbol.emit)
        if name in omit:
            entry['status'] = 'omitted'
            entry['reason'] = omit[name]
            self.put(decl.coord, '/* %s: left out (%s); a handwritten replacement is linked. */\n%s;'
                     % (name, omit[name], prototype))
            self.note_statics(node, name)
            return
        if reasons:
            entry['status'] = 'error'
            entry['error'] = '; '.join(sorted({r for r, _ in reasons}))
            self.put(decl.coord, '/* %s: NOT LOWERED: %s. */\n%s%s;'
                     % (name, entry['error'], 'static ' if storage == 'static' else '', prototype))
            return
        # The body is written to a buffer of its own, so that a failure
        # leaves the file without half a function.
        saved_out, saved_line = self.out, (self.line_file, self.line_number)
        saved_reports = {key: copy.copy(value) for key, value in self.report.items() if key != 'functions'}
        self.out = []
        self.function = FunctionState(symbol)
        self.switch_types = []
        self.address_taken = address_taken(node.body)
        self.set_once = set_once(node.body) - self.address_taken - set(n for n in type.names or [] if n)
        self.pointer_reach = {}
        saved_scope = self.scope
        self.scope = Scope(saved_scope)
        try:
            for parameter_type, parameter_name in zip(type.parameters or [], type.names):
                if parameter_name is None:
                    continue
                parameter = Symbol(parameter_name, parameter_type, 'var', 'auto', 1, decl.coord)
                parameter.emit = self.host_name(parameter_name)
                parameter.memory = parameter_name in self.address_taken or isinstance(parameter_type, Record)
                self.scope.symbols[parameter_name] = parameter
            if any(self.host_name(n) != n for n in type.names if n):
                names = [self.host_name(n) if n else n for n in type.names]
                renamed = Function(type.result, type.parameters, type.variadic, names)
                prototype = self.declare(renamed, symbol.emit)
            self.line_file = self.line_number = None
            self.put(decl.coord, '%s%s' % ('static ' if storage == 'static' else '', prototype))
            self.emit('{')
            self.line_number = None
            mark = len(self.out)
            self.block_items(node.body, '    ')
            items = node.body.block_items or []
            if not isinstance(type.result, Void) and (not items or isinstance(
                    items[-1], (c_ast.FuncCall, c_ast.Assignment, c_ast.UnaryOp, c_ast.Decl))):
                # The function ends behind a plain statement.
                self.emit('    return %s;' % self.no_value(items[-1].coord if items else decl.coord,
                                                       'ends without a return'))
            self.emit('}')
            if self.function.temps:
                self.out[mark:mark] = ['    %s;' % t for t in self.function.temps]
            body = self.out
            entry['status'] = 'lowered'
            entry['temporaries'] = len(self.function.temps)
            self.out = saved_out
            self.out.extend(body)
            self.line_file = self.line_number = None
        except LowerError as error:
            self.out = saved_out
            self.line_file, self.line_number = saved_line
            for key, value in saved_reports.items():
                self.report[key] = value
            entry['status'] = 'error'
            where = self.current_coord
            entry['error'] = '%s (line %s)' % (error, where.line if where else '?')
            self.put(decl.coord, '/* %s: NOT LOWERED: %s. */\n%s%s;'
                     % (name, entry['error'].replace('*/', '* /'), 'static ' if storage == 'static' else '', prototype))
        finally:
            self.scope = saved_scope
            self.function = None
            self.pending = []

    def block_items(self, compound, indent):
        for item in compound.block_items or []:
            self.statement(item, indent)

    def note_statics(self, node, name):
        """The file's own statics that a left-out function uses: its
        replacement cannot see them."""
        used = set()

        class Finder(c_ast.NodeVisitor):
            def visit_ID(inner, identifier):
                symbol = self.scope.find(identifier.name)
                if symbol is not None and symbol.level == 0 and symbol.storage == 'static':
                    used.add(identifier.name)

        Finder().visit(node.body)
        for static in sorted(used):
            self.report['omitted_statics'].append(dict(function=name, static=static))

    def run(self, tree, source_file):
        self.source_file = source_file
        self.switch_types = []
        self.address_taken = set()
        for node in tree.ext:
            try:
                self.external(node)
            except LowerError as error:
                coord = node.coord
                name = getattr(node, 'name', None) or '?'
                self.pending = []
                self.report.setdefault('declaration_errors', []).append(
                    dict(file=self.relative(coord.file) if coord else None, line=coord.line if coord else None,
                         name=name, error=str(error)))
                self.put(coord, '/* %s: NOT LOWERED: %s. */' % (name, str(error).replace('*/', '* /')))
        return '\n'.join(self.out) + '\n'


class IntPtr(Int):
    """The type of a temporary that holds a pointer cast to long."""

    def __init__(self):
        Int.__init__(self, 'long')
        self.host = 'intptr_t'


def dos_size_or_none(type):
    try:
        return dos_size(type)
    except LowerError:
        return None


def host_size_or_none(type):
    try:
        return host_size(type)
    except LowerError:
        return None


# Routines that take a pointer and a count of bytes: name -> (positions of
# the pointers, position of the count). Other routines: by the names of
# their parameters (reach_arguments).
def set_once(body):
    """Names that exactly one statement of a function body sets: one
    assignment with = or one initializer, and no other assignment, ++ or
    --. (A name declared twice in the body counts twice.)"""
    count = collections.Counter()

    class Finder(c_ast.NodeVisitor):
        def visit_Assignment(inner, node):
            if isinstance(node.lvalue, c_ast.ID):
                count[node.lvalue.name] += 1 if node.op == '=' else 2
            inner.generic_visit(node)

        def visit_UnaryOp(inner, node):
            if node.op in ('++', '--', 'p++', 'p--') and isinstance(node.expr, c_ast.ID):
                count[node.expr.name] += 2
            inner.generic_visit(node)

        def visit_Decl(inner, node):
            if node.name:
                count[node.name] += 1 if node.init is not None else 0
                declared[node.name] += 1
            inner.generic_visit(node)

    declared = collections.Counter()
    Finder().visit(body)
    return {name for name, times in count.items() if times == 1 and declared[name] <= 1}


def without_effect(node):
    """An expression of names, constants, members, elements, casts,
    addresses and sums: valued a second time it changes nothing."""
    if isinstance(node, (c_ast.Constant, c_ast.ID, c_ast.Typename)):
        return True
    if isinstance(node, c_ast.UnaryOp):
        return node.op in ('-', '+', '~', '!', '&', '*', 'sizeof') and (node.op == 'sizeof'
                                                                         or without_effect(node.expr))
    if isinstance(node, c_ast.BinaryOp):
        return node.op in ('+', '-', '*') and without_effect(node.left) and without_effect(node.right)
    if isinstance(node, c_ast.Cast):
        return without_effect(node.expr)
    if isinstance(node, c_ast.StructRef):
        return without_effect(node.name)
    if isinstance(node, c_ast.ArrayRef):
        return without_effect(node.name) and without_effect(node.subscript)
    return False


def plain_arithmetic(node):
    """Only names, constants, casts, sizeof and operators without an
    effect: an expression that can be valued a second time."""
    if isinstance(node, (c_ast.Constant, c_ast.ID, c_ast.Typename)):
        return True
    if isinstance(node, c_ast.UnaryOp):
        return node.op in ('-', '+', '~', '!', 'sizeof') and (node.op == 'sizeof' or plain_arithmetic(node.expr))
    if isinstance(node, c_ast.BinaryOp):
        return node.op not in ('&&', '||') and plain_arithmetic(node.left) and plain_arithmetic(node.right)
    if isinstance(node, c_ast.Cast):
        return plain_arithmetic(node.expr)
    return False


def macro_argument(x):
    """The text of x as one argument of a macro."""
    text = strip(x.text)
    return x.text if ',' in text else text


CHECK_SUFFIX = {'int16_t': 'I16', 'uint16_t': 'U16', 'int32_t': 'I32', 'uint32_t': 'U32'}

BLOCK_ROUTINES = {
    'memcpy': ((0, 1), 2), 'memmove': ((0, 1), 2), 'memcmp': ((0, 1), 2), 'memset': ((0,), 2),
    'strncpy': ((0,), 2), 'read': ((1,), 2), 'write': ((1,), 2), 'memory_copy': ((0, 1), 2),
}


def sethi_ullman(a, b):
    """The label of an operator from those of its operands."""
    return max(a, b) if a != b else a + 1


CHAINS = ('+', '*', '&', '|', '^')


# How a place is reported where Borland's order is not known.
OPEN_ORDER = 'not established for this shape, %s first chosen (%s)'


def default_order(a, b, op):
    """Which operand of a binary operator Borland evaluates first when the
    order can be seen: 'left', 'right', or None where it was not
    established. From tests/native/lower/cases/order.c (the mechanism in
    the compiler is not known; these rules give what it was seen to do):

    An operand is heavy when it holds a call, a conversion to a wider
    type or long * / % << >>. Each operand has a label, the number of
    Sethi and Ullman: a plain operand 0, a heavy leaf 1, an operator on
    two operands their higher label, or that plus one when they are equal.
    Counted over calls alone when both operands call, over all that is
    heavy otherwise.
    - A long division or remainder: the right operand first, always (it
      is pushed first for the library routine).
    - a + b where both are sums (the same for * & | ^): the left first.
    - Otherwise the operand with the higher label first; with equal
      labels the left one, except a + (b + c), where a is no sum: the
      right one (the same for * & | ^).
    - No heavy operand, an assignment or ++ inside an operand, or a shape
      marked as not tried: not established."""
    if 'order-left' in Rules.wrong:
        return 'left'
    if a.unsure or b.unsure or a.inner or b.inner:
        return None
    if op in ('/', '%') and isinstance(a.type, Int) and a.type.rank == 3:
        return 'right'
    if not a.heavy and not b.heavy:
        return None
    if a.calls and b.calls:
        left, right = a.clabel, b.clabel
    else:
        left, right = a.label, b.label
    if op in CHAINS:
        if '*?' in (a.chain, b.chain) and op == '*':
            return None
        if a.chain == op and b.chain == op:
            return 'left'
        if b.chain == op and left == right:
            return 'right'
    return 'left' if left >= right else 'right'


def default_assign_order(target, value, compound=False):
    """Which of the place assigned to and the value assigned Borland
    evaluates first: 'target', 'value' or None. The value, unless finding
    the place has the higher label (see default_order); the place is
    read, for += and the like, after both. For += on an 8-bit place the
    place weighs as an operator on it and a heavy leaf."""
    if 'order-left' in Rules.wrong:
        return 'target'
    if target.unsure or value.unsure or target.inner or value.inner:
        return None
    if target.calls and value.calls:
        left, right = target.clabel, value.clabel
    else:
        left, right = target.label, value.label
    if compound and isinstance(target.type, Int) and target.type.bits == 8:
        left = sethi_ullman(left, 1)
    return 'target' if left > right else 'value'


def strip(text):
    """Without one pair of parentheses around the whole."""
    if text.startswith('(') and text.endswith(')'):
        depth = 0
        quote = None
        index = 0
        while index < len(text):
            char = text[index]
            if quote:
                if char == '\\':
                    index += 1
                elif char == quote:
                    quote = None
            elif char in '"\'':
                quote = char
            elif char == '(':
                depth += 1
            elif char == ')':
                depth -= 1
                if depth == 0 and index != len(text) - 1:
                    return text
            index += 1
        inner = text[1:-1]
        # A cast in front must stay a cast: "(int16_t)(x)" is not wrapped.
        return inner
    return text


def last_line(node):
    last = [node.coord.line if node.coord else 0]

    class Finder(c_ast.NodeVisitor):
        def generic_visit(inner, item):
            if item.coord is not None and item.coord.line and item.coord.line > last[0]:
                last[0] = item.coord.line
            for child in item:
                inner.visit(child)

    Finder().visit(node)
    return last[0]


def address_taken(body):
    """Names whose address is taken somewhere in a function body."""
    names = set()

    class Finder(c_ast.NodeVisitor):
        def visit_UnaryOp(inner, node):
            if node.op == '&':
                target = node.expr
                while isinstance(target, (c_ast.StructRef, c_ast.ArrayRef)):
                    target = target.name
                if isinstance(target, c_ast.ID):
                    names.add(target.name)
            inner.generic_visit(node)

    Finder().visit(body)
    return names

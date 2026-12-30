"""Run inside gdb by function_diff.py: writes the types of the global
variables and functions of the shared object as JSON.

  gdb -batch -x function_diff_types.py with DIFF_SO, DIFF_NAMES, DIFF_OUT set"""
import json
import os

import gdb

gdb.execute('file ' + os.environ['DIFF_SO'])
names = json.load(open(os.environ['DIFF_NAMES']))
records = {}
pointees = {}      # name of a pointed-at record -> its type


def describe(t):
    t = t.strip_typedefs()
    code = t.code
    if code in (gdb.TYPE_CODE_INT, gdb.TYPE_CODE_CHAR, gdb.TYPE_CODE_ENUM, gdb.TYPE_CODE_BOOL):
        signed = True
        try:
            signed = t.is_signed
        except AttributeError:
            signed = not str(t).startswith(('uint', 'unsigned'))
        return ['i', t.sizeof, bool(signed)]
    if code == gdb.TYPE_CODE_PTR:
        target = t.target().strip_typedefs()
        name = 'func' if target.code == gdb.TYPE_CODE_FUNC else str(target)
        if target.code == gdb.TYPE_CODE_STRUCT and target.sizeof and name not in pointees:
            pointees[name] = None
            pointees[name] = describe(target)
        return ['p', name]
    if code == gdb.TYPE_CODE_ARRAY:
        element = t.target()
        size = element.strip_typedefs().sizeof
        return ['a', t.sizeof // size if size else 0, describe(element)]
    if code in (gdb.TYPE_CODE_STRUCT, gdb.TYPE_CODE_UNION):
        key = t.tag or t.name or 'anonymous:%d:%s' % (t.sizeof, ','.join(f.name or '' for f in t.fields()))
        if key not in records:
            records[key] = None
            fields = [[f.name, f.bitpos // 8, describe(f.type), f.bitsize] for f in t.fields()]
            records[key] = ['s' if code == gdb.TYPE_CODE_STRUCT else 'u', t.sizeof, fields]
        return ['r', key]
    if code == gdb.TYPE_CODE_VOID:
        return ['v']
    if code == gdb.TYPE_CODE_FLT:
        return ['f', t.sizeof]
    return ['?', str(t)]


variables, functions = {}, {}
for name in names:
    symbol = gdb.lookup_global_symbol(name) or gdb.lookup_static_symbol(name)
    if symbol is None or symbol.type is None:
        continue
    t = symbol.type
    if t.code == gdb.TYPE_CODE_FUNC:
        functions[name] = dict(
            result=describe(t.target()), arguments=[describe(f.type) for f in t.fields()],
            varargs=str(t).rstrip(')').endswith('...'),
            file=symbol.symtab.filename if symbol.symtab else '', line=symbol.line)
    else:
        variables[name] = describe(t)
json.dump(dict(variables=variables, functions=functions, records=records, pointees=pointees), open(os.environ['DIFF_OUT'], 'w'))

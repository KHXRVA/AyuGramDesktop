import base64
import os
import re
import struct

_line = re.compile(r'^([\w.]+)#([0-9a-f]+)((?:\s+\{[^}]*\})?)((?:\s+[\w]+:[^\s]+)*)\s*=\s*([\w.<>% ]+);')
_constructors = {}
_functions = {}
_by_id = {}
_classes = {}
_loaded = False
PREFIX = re.compile(r'^(?:TLMethod_|TLGen_(?:[A-Z]\w*?_)?|TL_)')


def _parse():
    global _loaded
    if _loaded:
        return
    _loaded = True
    target = _constructors
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'api.tl')
    with open(path, encoding='utf-8') as file:
        for line in file:
            line = line.strip()
            if line == '---functions---':
                target = _functions
            elif line == '---types---':
                target = _constructors
            match = _line.match(line)
            if not match:
                continue
            fields = [tuple(item.split(':', 1)) for item in match.group(4).split()]
            entry = (match.group(1), int(match.group(2), 16), fields, match.group(5).strip())
            target[match.group(1).replace('.', '_')] = entry
            _by_id[entry[1]] = entry


def _short(name):
    name = str(name).rsplit('.', 1)[-1].rsplit('$', 1)[-1]
    return PREFIX.sub('', name)


class TLObject:
    _entry = None
    flags = 0
    disableFree = False

    def __init__(self, **values):
        self.__dict__.update(values)

    def __getattr__(self, name):
        if name.startswith('__'):
            raise AttributeError(name)
        entry = type(self)._entry
        if entry:
            for key, kind in entry[2]:
                if key == name:
                    plain = kind.split('?', 1)[-1]
                    if kind.startswith(('Vector<', 'vector<')):
                        value = JavaList()
                        self.__dict__[name] = value
                        return value
                    if '?' in kind:
                        return False if plain == 'true' else 0 if plain in ('int', 'long') else None
                    return {'int': 0, 'long': 0, 'double': 0.0, 'string': '', 'bytes': b'', 'Bool': False}.get(plain)
        if not name.startswith('_'):
            return None
        raise AttributeError(name)

    def freeResources(self):
        pass

    def __repr__(self):
        return '%s(%s)' % (type(self).__name__, ', '.join('%s=%r' % item for item in self.__dict__.items()))


class JavaList(list):
    def add(self, *args):
        if len(args) == 2:
            self.insert(args[0], args[1])
        else:
            self.append(args[0])
        return True

    def addAll(self, items):
        self.extend(items)
        return True

    def get(self, index):
        return self[index]

    def set(self, index, value):
        self[index] = value

    def size(self):
        return len(self)

    def isEmpty(self):
        return not self

    def contains(self, value):
        return value in self

    def indexOf(self, value):
        return self.index(value) if value in self else -1


class Error:
    def __init__(self, value):
        self.code = value.get('code', 0)
        self.text = value.get('text', '')

    def __repr__(self):
        return 'Error(%s, %s)' % (self.code, self.text)


def class_for(name):
    _parse()
    known = _classes.get(name)
    if known:
        return known
    short = _short(name)
    if name.startswith('TLMethod_'):
        entry = _functions.get(short)
    else:
        entry = _constructors.get(short) or _functions.get(short)
    if not entry and name.startswith('TLGen_'):
        rest = name[len('TLGen_'):]
        entry = _constructors.get(rest) or _constructors.get(rest.split('_', 1)[-1])
    if entry:
        title = 'TL_' + entry[0].replace('.', '_')
        made = _classes.get(title) if name != title else None
        made = made or type(title, (TLObject,), {'_entry': entry})
        _classes.setdefault(title, made)
    else:
        made = type(name, (TLObject,), {})
    _classes[name] = made
    return made


def make(name, **values):
    return class_for(name)(**values)


def method_ids(name, part=False):
    _parse()
    short = _short(name)
    return [
        entry[1] for key, entry in _functions.items()
        if key == short or (part and short.lower() in key.lower())
    ]


def is_update(name, part=False):
    short = _short(name).lower()
    names = ('updatenewmessage', 'updatenewchannelmessage')
    return any(item == short or (part and short in item) for item in names)


def same_name(name, hook, part=False):
    a, b = _short(name), _short(hook)
    return a == b or (part and b.lower() in a.lower())


class Reader:
    def __init__(self, data):
        self.data = data
        self.position = 0

    def take(self, pattern, size):
        value = struct.unpack_from(pattern, self.data, self.position)[0]
        self.position += size
        return value

    def bytes(self):
        size = self.data[self.position]
        head = 1
        if size == 254:
            size = int.from_bytes(self.data[self.position + 1:self.position + 4], 'little')
            head = 4
        start = self.position + head
        self.position = start + size + (-(head + size) % 4)
        return self.data[start:start + size]

    def value(self, kind):
        if kind in ('int', '#'):
            return self.take('<i', 4)
        if kind == 'long':
            return self.take('<q', 8)
        if kind == 'double':
            return self.take('<d', 8)
        if kind == 'string':
            return self.bytes().decode('utf-8', 'replace')
        if kind == 'bytes':
            return self.bytes()
        if kind in ('int128', 'int256'):
            size = 16 if kind == 'int128' else 32
            self.position += size
            return self.data[self.position - size:self.position]
        if kind == 'Bool':
            return self.take('<I', 4) == 0x997275b5
        vector = re.match(r'[Vv]ector<(.+)>$', kind)
        if vector:
            if kind[0] == 'V':
                self.take('<I', 4)
            return JavaList(self.value(vector.group(1)) for _ in range(self.take('<i', 4)))
        return self.object()

    def object(self):
        number = self.take('<I', 4)
        if number == 0x1cb5c415:
            count = self.take('<i', 4)
            return JavaList(self.object() for _ in range(count))
        if number in (0x997275b5, 0xbc799737):
            return number == 0x997275b5
        entry = _by_id.get(number)
        if not entry:
            raise ValueError('Unknown constructor %08x' % number)
        item = class_for('TL_' + entry[0].replace('.', '_'))()
        flags = {}
        for name, kind in entry[2]:
            if kind == '#':
                flags[name] = self.value('#')
                setattr(item, name, flags[name])
                continue
            if '?' in kind:
                bit, kind = kind.split('?', 1)
                field, _, index = bit.partition('.')
                present = bool(flags[field] >> int(index) & 1)
                if kind == 'true':
                    setattr(item, name, present)
                elif present:
                    setattr(item, name, self.value(kind))
                continue
            setattr(item, name, self.value(kind))
        return item


def _pack_bytes(value):
    if isinstance(value, str):
        value = value.encode('utf-8', 'surrogatepass')
    value = bytes(value or b'')
    head = bytes([len(value)]) if len(value) < 254 else b'\xfe' + len(value).to_bytes(3, 'little')
    return head + value + b'\0' * (-(len(head) + len(value)) % 4)


def _pack(kind, value):
    if kind in ('int', '#'):
        return struct.pack('<I', int(value or 0) & 0xffffffff)
    if kind == 'long':
        return struct.pack('<Q', int(value or 0) & 0xffffffffffffffff)
    if kind == 'double':
        return struct.pack('<d', float(value or 0))
    if kind in ('string', 'bytes'):
        return _pack_bytes(value)
    if kind in ('int128', 'int256'):
        return bytes(value)
    if kind == 'Bool':
        return struct.pack('<I', 0x997275b5 if value else 0xbc799737)
    vector = re.match(r'[Vv]ector<(.+)>$', kind)
    if vector:
        items = list(value or [])
        head = struct.pack('<I', 0x1cb5c415) if kind[0] == 'V' else b''
        return head + struct.pack('<i', len(items)) + b''.join(_pack(vector.group(1), item) for item in items)
    if value is None:
        raise ValueError('A required field of type %s is empty' % kind)
    return _object(value)


def _object(item):
    if isinstance(item, bool):
        return _pack('Bool', item)
    entry = type(item)._entry
    if not entry:
        raise ValueError('Unknown Telegram type ' + type(item).__name__)
    result = [struct.pack('<I', entry[1])]
    masks = {}
    values = item.__dict__
    for name, kind in entry[2]:
        if '?' in kind:
            bit, plain = kind.split('?', 1)
            field, _, index = bit.partition('.')
            value = values.get(name)
            present = bool(value) if plain == 'true' or isinstance(value, (list, bool)) and plain != 'Bool' else value is not None
            if present and plain in ('int', 'long') and value == 0 and not (int(values.get(field) or 0) >> int(index) & 1):
                present = False
            masks[field] = masks.get(field, 0) | (int(present) << int(index))
    for name, kind in entry[2]:
        if kind == '#':
            result.append(_pack('#', masks.get(name, 0)))
        elif '?' in kind:
            bit, plain = kind.split('?', 1)
            field, _, index = bit.partition('.')
            if plain != 'true' and masks[field] >> int(index) & 1:
                result.append(_pack(plain, values.get(name)))
        else:
            result.append(_pack(kind, getattr(item, name)))
    return b''.join(result)


def decode(data):
    _parse()
    return Reader(base64.b64decode(data)).object()


def decode_result(method, data):
    _parse()
    entry = _by_id.get(int(method) & 0xffffffff)
    raw = base64.b64decode(data)
    kind = entry[3] if entry else ''
    if kind.startswith(('Vector<', 'vector<')) or kind == 'Bool':
        return Reader(raw).value(kind)
    return Reader(raw).object()


def encode(item):
    _parse()
    return base64.b64encode(_object(item)).decode('ascii')


def name_of(number):
    _parse()
    entry = _by_id.get(int(number) & 0xffffffff)
    return 'TL_' + entry[0].replace('.', '_') if entry else ''

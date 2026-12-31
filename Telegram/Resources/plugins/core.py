import builtins
import io
import json
import os
import re
import sys
import threading
import time
import traceback
import types

HERE = os.path.dirname(os.path.abspath(__file__))
SHARED = {'tl', 'text_entities', 'markdown_utils', 'extera_utils', 'plugin_check'}
OWN = {
    'yoru', 'base_plugin', 'log_utils', 'client_utils', 'android_utils', 'file_utils', 'hook_utils',
    'java_bridge', 'messages', 'ui', 'ui.alert', 'ui.bulletin', 'ui.settings', 'handlers',
}
ROOTS = ('java', 'javax', 'android', 'androidx', 'dalvik', 'kotlin', 'okhttp3', 'de', 'com', 'org')
KEEP = re.compile(r'^(?:org|com|de)(?:\.(?:telegram|exteragram|google|android|robv|json|webrtc|radolyn)(?:\.|$)|$)')
contexts = {}
_code = {}
_out = None
_out_lock = threading.Lock()


def plain(value):
    if hasattr(value, 'to_json'):
        return value.to_json()
    if isinstance(value, (set, frozenset, tuple)):
        return list(value)
    if isinstance(value, bytes):
        return value.decode('utf-8', 'replace')
    return str(value)


def write(data):
    line = json.dumps(data, default=plain).encode('ascii') + b'\n'
    with _out_lock:
        view = memoryview(line)
        while view:
            view = view[_out.write(view):]


def log(text, level='info', plugin=''):
    write({'t': 'cmd', 'p': plugin, 'm': 'log', 'a': {'text': str(text)[:8000], 'level': level}})


class LogStream(io.TextIOBase):
    def __init__(self):
        self._buffer = ''
        self._lock = threading.Lock()

    def writable(self):
        return True

    def write(self, text):
        with self._lock:
            self._buffer += str(text)
            *lines, self._buffer = self._buffer.split('\n')
        for line in lines:
            if line.strip():
                log(line)
        return len(text)


def start_output():
    global _out
    _out = os.fdopen(os.dup(1), 'wb', buffering=0)
    os.dup2(2, 1)
    sys.stdout = LogStream()
    sys.stderr = LogStream()


def owner_of(trace):
    result = ''
    while trace:
        result = trace.tb_frame.f_globals.get('__yoru__', result)
        trace = trace.tb_next
    return result


def thread_failed(args):
    if args.exc_type is SystemExit:
        return
    text = ''.join(traceback.format_exception(args.exc_type, args.exc_value, args.exc_traceback))
    log(text, 'error', owner_of(args.exc_traceback))


_thread_start = threading.Thread.start


def thread_start(self):
    frame = sys._getframe(1)
    while frame:
        owner = frame.f_globals.get('__yoru__')
        if owner:
            self._yoru = owner
            break
        frame = frame.f_back
    _thread_start(self)


def drop(name):
    context = contexts.pop(name, None)
    if context is None:
        return 0
    worker = context.module('yoru')
    worker.finish()
    worker.join(2)
    end = time.monotonic() + 1
    while True:
        left = sum(getattr(item, '_yoru', '') == name for item in threading.enumerate())
        if not left or time.monotonic() > end:
            break
        time.sleep(0.05)
    sys.modules.pop(name, None)
    return left


def makedirs(name, mode=0o777, exist_ok=False):
    name = os.path.abspath(os.fspath(name))
    if os.path.isdir(name):
        if not exist_ok:
            raise FileExistsError(name)
        return
    parent = os.path.dirname(name)
    roots = [os.path.abspath(item.data_dir) for item in list(contexts.values()) if item.data_dir]
    if parent != name and not os.path.isdir(parent) and any(parent.startswith(root) for root in roots):
        makedirs(parent, mode, True)
    os.mkdir(name, mode)


class Context:
    def __init__(self, plugin_id):
        self.id = plugin_id
        self.data_dir = ''
        self.modules = {}
        self.builtins = dict(vars(builtins))
        self.builtins['__import__'] = self.importer
        self.builtins['open'] = self.open
        self.builtins['print'] = self.print

    def open(self, file, *args, **kwargs):
        if isinstance(file, (str, os.PathLike)) and self.data_dir and not os.path.isabs(os.fspath(file)):
            file = os.path.join(self.data_dir, os.fspath(file))
        return open(file, *args, **kwargs)

    def print(self, *args, sep=' ', end='\n', file=None, flush=False):
        if file is not None:
            print(*args, sep=sep, end=end, file=file, flush=flush)
        else:
            log((' ' if sep is None else sep).join(map(str, args)), 'info', self.id)

    def importer(self, name, globals=None, locals=None, fromlist=(), level=0):
        if level or not self.owns(name):
            return builtins.__import__(name, globals, locals, fromlist, level)
        module = self.module(name)
        if not fromlist:
            return self.module(name.split('.', 1)[0])
        for item in fromlist:
            if name + '.' + item in OWN:
                self.module(name + '.' + item)
        return module

    def owns(self, name):
        root = name.split('.', 1)[0]
        return root in OWN or (root in ROOTS and (root not in ('org', 'com', 'de') or bool(KEEP.match(name))))

    def module(self, name):
        module = self.modules.get(name)
        if module is not None:
            return module
        parent, _, short = name.rpartition('.')
        holder = self.module(parent) if parent else None
        if name.split('.', 1)[0] in ROOTS:
            module = self.module('java_bridge').JavaModule(name)
            module.__path__ = []
            self.modules[name] = module
        else:
            module = self.execute(name)
        if holder is not None:
            setattr(holder, short, module)
        return module

    def execute(self, name):
        if name not in OWN:
            raise ModuleNotFoundError('No module named %r' % name)
        if name not in _code:
            path = os.path.join(HERE, *name.split('.')) + '.py'
            if not os.path.exists(path):
                path = os.path.join(HERE, name, '__init__.py')
            with open(path, encoding='utf-8') as file:
                _code[name] = compile(file.read(), path, 'exec', dont_inherit=True)
        module = self.empty(name)
        self.modules[name] = module
        exec(_code[name], module.__dict__)
        return module

    def empty(self, name):
        module = types.ModuleType(name)
        module.__dict__.update(__builtins__=self.builtins, __yoru__=self.id, __context__=self)
        return module


def read(control):
    stream = os.fdopen(os.dup(0), 'rb')
    while True:
        line = stream.readline()
        if not line:
            break
        try:
            message = json.loads(line)
        except ValueError:
            continue
        name = message.get('p', '')
        if not name:
            control(message)
            continue
        context = contexts.get(name)
        if context is None:
            context = contexts[name] = Context(name)
            context.module('handlers')
        context.module('yoru').receive(message)
    stop()


def stop():
    for context in list(contexts.values()):
        context.module('yoru').finish()
    end = time.monotonic() + 1.5
    for context in list(contexts.values()):
        context.module('yoru').join(max(end - time.monotonic(), 0))
    os._exit(0)

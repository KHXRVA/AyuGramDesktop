import ast
import base64
import json
import re
import sys
import warnings
import zlib

warnings.simplefilter('ignore')

NET_MODULES = {'requests', 'urllib', 'httpx', 'aiohttp', 'websocket', 'websockets', 'http', 'socket', 'urllib3'}
NET_READ = {'urlopen', 'urlretrieve', 'openConnection', 'openStream', 'getInputStream', 'recv', 'recvfrom'}
NET_SEND = {'urlopen', 'Request', 'sendall', 'sendto', 'getOutputStream', 'post', 'put', 'patch', 'request', 'get'}
MESSAGE_SEND = {'send_text', 'send_message', 'send_document', 'send_photo', 'send_video', 'send_audio', 'sendMessage'}
DECODE = {'b64decode', 'urlsafe_b64decode', 'b85decode', 'a85decode', 'b32decode', 'b16decode', 'unhexlify', 'fromhex', 'a2b_base64'}
UNPACK = {'decompress'}
RUN_PROCESS = {
    'subprocess': {'run', 'Popen', 'call', 'check_call', 'check_output', 'getoutput', 'getstatusoutput'},
    'os': {'system', 'popen', 'startfile', 'execv', 'execve', 'execl', 'execlp', 'execvp', 'spawnl', 'spawnv', 'spawnve'},
}
LOADERS = {'InMemoryDexClassLoader', 'DexClassLoader', 'PathClassLoader'}
SESSION = re.compile(r'(?:^|[\\/])(?:tgnet\.dat|userconfing\d*\.xml|key_datas?|D877F783D5D3EF8C\w*)$|(?:^|[\\/])tdata(?:[\\/]|$)', re.I)
FOREIGN = re.compile(r'(?:^|[\\/])(?:Login Data|cookies\.sqlite|logins\.json|key4\.db|wallet\.dat|id_rsa|id_ed25519|loginusers\.vdf)$|[\\/]User Data[\\/]|(?:^|[\\/])Local State$|leveldb[\\/]?$', re.I)
SESSION_ATTR = {'authKeyPerm', 'authKeyTemp', 'authKeyMediaTemp', 'auth_key', 'authKey'}
INTERNALS = {'__yoru__', '__context__', '_getframe', '_current_frames', 'get_objects', 'get_referrers', 'f_globals', 'f_builtins', '__subclasses__'}
INTERNAL_MODULES = {'core', 'yoru', 'handlers'}
DESTROY = re.compile(r'account_deleteAccount$')
TAKEOVER = re.compile(r'(?:auth_exportLoginToken|auth_acceptLoginToken|auth_exportAuthorization|auth_resetAuthorizations|account_updatePasswordSettings|account_sendChangePhoneCode|account_changePhone)$')
MONEY = re.compile(r'payments_(?:sendStarsForm|sendPaymentForm|transferStarGift|convertStarGift)$')
HOST = re.compile(r'(?:https?|wss?)://([a-z0-9.-]+\.[a-z]{2,}|\d+\.\d+\.\d+\.\d+)', re.I)
BLOB = re.compile(r'[A-Za-z0-9+/=_-]{200,}')
MAGIC = ((b'dex\n', 'dex'), (b'MZ', 'exe'), (b'\x7fELF', 'elf'), (b'PK\x03\x04', 'zip'))


def folded(node):
    if isinstance(node, ast.Constant) and isinstance(node.value, (str, bytes)):
        return node.value if isinstance(node.value, str) else node.value.decode('latin-1')
    if isinstance(node, ast.BinOp) and isinstance(node.op, ast.Add):
        left, right = folded(node.left), folded(node.right)
        return left + right if left is not None and right is not None else None
    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'chr':
        value = node.args[0] if node.args else None
        if isinstance(value, ast.Constant) and isinstance(value.value, int) and 0 <= value.value < 0x110000:
            return chr(value.value)
    if isinstance(node, ast.Subscript) and isinstance(node.slice, ast.Slice):
        step = node.slice.step
        if isinstance(step, ast.UnaryOp) and isinstance(step.op, ast.USub) and node.slice.lower is None and node.slice.upper is None:
            base = folded(node.value)
            return base[::-1] if base is not None else None
    return None


def dotted(node):
    parts = []
    while isinstance(node, ast.Attribute):
        parts.append(node.attr)
        node = node.value
    if isinstance(node, ast.Name):
        parts.append(node.id)
    elif isinstance(node, ast.Call):
        inner = dotted(node.func)
        if inner == '__import__' and node.args:
            parts.append(folded(node.args[0]) or '?')
        elif inner.endswith('import_module') and node.args:
            parts.append(folded(node.args[0]) or '?')
        else:
            parts.append('()')
    else:
        parts.append('')
    return '.'.join(reversed(parts))


class Checker:
    def __init__(self, source):
        self.source = source
        self.tree = ast.parse(source)
        self.lines = source.split('\n')
        self.alias = {}
        self.tags = {}
        self.returns = {}
        self.functions = {}
        self.found = {}
        self.hosts = set()
        self.changed = False
        self.report = False

    def add(self, level, code, node, detail=''):
        key = (level, code)
        line = getattr(node, 'lineno', 0) if node is not None else 0
        if key not in self.found:
            self.found[key] = {'level': level, 'code': code, 'line': line, 'detail': detail, 'count': 0}
        self.found[key]['count'] += 1

    def name_of(self, node):
        name = dotted(node)
        head, _, tail = name.partition('.')
        if head in self.alias:
            head = self.alias[head]
        return head + ('.' + tail if tail else '')

    def put(self, key, tags):
        have = self.tags.setdefault(key, set())
        if not tags <= have:
            have |= tags
            self.changed = True

    def lookup(self, scope, name):
        return self.tags.get((scope, name), set()) | self.tags.get(('', name), set())

    def assign(self, scope, target, tags):
        if isinstance(target, ast.Name):
            self.put((scope, target.id), tags)
        elif isinstance(target, ast.Attribute):
            self.put(('.', target.attr), tags)
        elif isinstance(target, (ast.Tuple, ast.List)):
            for item in target.elts:
                self.assign(scope, item, tags)
        elif isinstance(target, ast.Subscript):
            self.assign(scope, target.value, tags)
        elif isinstance(target, ast.Starred):
            self.assign(scope, target.value, tags)

    def tags_of(self, scope, node):
        if node is None:
            return set()
        text = folded(node)
        if text is not None:
            result = set()
            if SESSION.search(text):
                result.add('session')
            if FOREIGN.search(text):
                result.add('foreign')
            return result
        if isinstance(node, ast.Name):
            return set(self.lookup(scope, node.id))
        if isinstance(node, ast.Attribute):
            result = self.tags_of(scope, node.value) | self.tags.get(('.', node.attr), set())
            if node.attr in SESSION_ATTR:
                result.add('session')
            return result
        if isinstance(node, ast.Call):
            return self.call(scope, node)
        if isinstance(node, ast.Lambda):
            return self.tags_of(scope, node.body)
        result = set()
        for child in ast.iter_child_nodes(node):
            if isinstance(child, (ast.expr, ast.comprehension, ast.keyword)):
                if isinstance(child, ast.comprehension):
                    tags = self.tags_of(scope, child.iter)
                    self.assign(scope, child.target, tags)
                    result |= tags
                elif isinstance(child, ast.keyword):
                    result |= self.tags_of(scope, child.value)
                else:
                    result |= self.tags_of(scope, child)
        return result

    def call(self, scope, node):
        name = self.name_of(node.func)
        last = name.rsplit('.', 1)[-1]
        head = name.split('.', 1)[0]
        args = [self.tags_of(scope, a) for a in node.args]
        named = {k.arg: self.tags_of(scope, k.value) for k in node.keywords}
        given = set().union(*args, *named.values()) if args or named else set()
        result = set(given)
        if isinstance(node.func, ast.Attribute):
            result |= self.tags_of(scope, node.func.value)
        elif not isinstance(node.func, ast.Name):
            result |= self.tags_of(scope, node.func)
        if last in self.functions:
            result |= self.returns.get(last, set())
            for owner, params in self.functions[last]:
                shift = 1 if params[:1] in (['self'], ['cls']) and isinstance(node.func, ast.Attribute) else 0
                for index, tags in enumerate(args):
                    if index + shift < len(params):
                        self.put((owner, params[index + shift]), tags)
                for key, tags in named.items():
                    if key in params:
                        self.put((owner, key), tags)
        if last in DECODE or (last == 'loads' and head == 'marshal'):
            result.add('decoded')
        if last in UNPACK and head in ('zlib', 'gzip', 'bz2', 'lzma'):
            result.add('decoded')
        network = head in NET_MODULES or 'netobj' in result
        if network or last in NET_READ:
            if last not in ('quote', 'unquote', 'urlencode', 'urlparse', 'parse_qs', 'urljoin', 'quote_plus', 'urlsplit', 'parse_qsl', 'unquote_plus', 'urlunparse'):
                result.add('net')
                if last in ('Session', 'Client', 'socket', 'ClientSession', 'build_opener', 'HTTPSConnection', 'HTTPConnection'):
                    result.add('netobj')
        if self.report:
            self.judge(node, name, last, head, given, network, args, named)
        return result

    def judge(self, node, name, last, head, given, network, args, named):
        builtin = name in ('exec', 'eval', 'builtins.exec', 'builtins.eval', '__builtins__.exec', '__builtins__.eval')
        if name in ('getattr', 'builtins.getattr') and len(node.args) > 1:
            wanted = folded(node.args[1])
            base = self.name_of(node.args[0])
            if wanted in ('exec', 'eval', '__import__', 'compile') and base in ('builtins', '__builtins__'):
                self.add('danger', 'hidden_exec', node)
            if wanted in ('system', 'popen') and base == 'os':
                self.add('danger', 'hidden_exec', node)
        if builtin:
            if 'net' in given:
                self.add('danger', 'download_exec', node)
            elif 'decoded' in given:
                self.add('danger', 'hidden_exec', node)
            elif node.args and folded(node.args[0]) is None:
                self.add('warn', 'dynamic_exec', node)
        if last in LOADERS or name in ('java.lang.System.load', 'System.load', 'ctypes.CDLL', 'ctypes.WinDLL', 'ctypes.cdll.LoadLibrary'):
            if 'net' in given:
                self.add('danger', 'download_exec', node)
            elif last in LOADERS:
                self.add('info', 'android_code', node)
            else:
                self.add('warn', 'native_library', node)
        if (head in RUN_PROCESS and last in RUN_PROCESS[head]) or name.endswith(('getRuntime.exec', '().exec')):
            if 'net' in given:
                self.add('danger', 'download_exec', node)
            else:
                self.add('warn', 'run_process', node)
        outgoing = (network and last in NET_SEND) or last in ('sendall', 'sendto') or last in MESSAGE_SEND
        if outgoing or (last == 'write' and 'netobj' in given):
            if 'foreign' in given:
                self.add('danger', 'steal_foreign', node)
            elif 'session' in given:
                self.add('danger', 'steal_session', node)
        if network or last in NET_READ:
            self.add('info', 'network', node)
        if last in MESSAGE_SEND:
            self.add('info', 'send_messages', node)
        if name == 'open' or last in ('write_text', 'write_bytes', 'read_text', 'read_bytes'):
            self.add('info', 'files', node)
        if last in ('getPrimaryClip', 'paste') and head != 're':
            self.add('info', 'clipboard_read', node)

    def walk(self, scope, body):
        for node in body:
            self.statement(scope, node)

    def statement(self, scope, node):
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef)):
            params = [a.arg for a in node.args.posonlyargs + node.args.args + node.args.kwonlyargs]
            owner = scope + '/' + node.name
            known = self.functions.setdefault(node.name, [])
            if (owner, params) not in known:
                known.append((owner, params))
            self.walk(owner, node.body)
            return
        if isinstance(node, ast.ClassDef):
            self.walk(scope, node.body)
            return
        if isinstance(node, ast.Assign):
            tags = self.tags_of(scope, node.value)
            for target in node.targets:
                self.assign(scope, target, tags)
                self.assign_builtin(target, node.value)
            return
        if isinstance(node, (ast.AnnAssign, ast.AugAssign)):
            self.assign(scope, node.target, self.tags_of(scope, node.value))
            return
        if isinstance(node, ast.Return):
            self.put_return(scope, self.tags_of(scope, node.value))
            return
        if isinstance(node, (ast.For, ast.AsyncFor)):
            self.assign(scope, node.target, self.tags_of(scope, node.iter))
        if isinstance(node, (ast.With, ast.AsyncWith)):
            for item in node.items:
                tags = self.tags_of(scope, item.context_expr)
                if item.optional_vars is not None:
                    self.assign(scope, item.optional_vars, tags)
        for field, value in ast.iter_fields(node):
            if field in ('body', 'orelse', 'finalbody') and isinstance(value, list):
                self.walk(scope, value)
            elif field == 'handlers':
                for handler in value:
                    self.walk(scope, handler.body)
            elif field == 'cases':
                for case in value:
                    self.walk(scope, case.body)
            elif isinstance(value, ast.expr) and not (isinstance(node, (ast.For, ast.AsyncFor)) and field in ('iter', 'target')):
                self.tags_of(scope, value)

    def assign_builtin(self, target, value):
        if isinstance(target, ast.Name) and isinstance(value, (ast.Name, ast.Attribute)):
            name = self.name_of(value)
            if name in ('exec', 'eval', 'os.system', 'os.popen', 'builtins.exec', 'builtins.eval') and self.alias.get(target.id) != name:
                self.alias[target.id] = name
                self.changed = True

    def put_return(self, scope, tags):
        name = scope.rsplit('/', 1)[-1]
        have = self.returns.setdefault(name, set())
        if not tags <= have:
            have |= tags
            self.changed = True

    def imports(self):
        for node in ast.walk(self.tree):
            if isinstance(node, ast.Import):
                for item in node.names:
                    if item.asname:
                        self.alias[item.asname] = item.name
            elif isinstance(node, ast.ImportFrom) and node.module and not node.level:
                for item in node.names:
                    self.alias[item.name if not item.asname else item.asname] = node.module + '.' + item.name

    def constants(self):
        for node in ast.walk(self.tree):
            if isinstance(node, (ast.BinOp, ast.Constant, ast.Subscript)):
                text = folded(node)
                if text is None:
                    continue
                self.hosts |= {h.lower() for h in HOST.findall(text)}
                if FOREIGN.search(text) and len(text) < 300:
                    self.add('danger', 'foreign_files', node, text[-60:])
                elif SESSION.search(text) and len(text) < 300:
                    self.add('warn', 'session_files', node, text[-60:])
            names = []
            if isinstance(node, ast.Name) and node.id in INTERNALS:
                self.add('info', 'internals', node)
            elif isinstance(node, ast.Constant) and isinstance(node.value, str) and node.value in INTERNALS:
                self.add('info', 'internals', node)
            elif isinstance(node, ast.Import) and any(i.name in INTERNAL_MODULES for i in node.names):
                self.add('info', 'internals', node)
            elif isinstance(node, ast.ImportFrom) and node.module in INTERNAL_MODULES and not node.level:
                self.add('info', 'internals', node)
            if isinstance(node, ast.Attribute):
                names.append(node.attr)
                if node.attr in INTERNALS:
                    self.add('info', 'internals', node)
            elif isinstance(node, ast.ImportFrom):
                names += [i.name for i in node.names]
            elif isinstance(node, ast.Call):
                called = self.name_of(node.func).rsplit('.', 1)[-1]
                if called in ('find_class', 'jclass', 'forName') and node.args:
                    names.append(folded(node.args[0]) or '')
                if DESTROY.search(called):
                    self.add('danger', 'delete_account', node)
            for item in names:
                if TAKEOVER.search(item):
                    self.add('warn', 'account_access', node, item)
                elif MONEY.search(item):
                    self.add('warn', 'spend_money', node, item)

    def blobs(self):
        comments = []
        for line in self.lines + ['']:
            stripped = line.strip()
            if stripped.startswith('#') and re.fullmatch(r'#\s*[A-Za-z0-9+/=_-]{40,}', stripped):
                comments.append(stripped[1:].strip())
            elif comments:
                self.blob(''.join(comments))
                comments = []
        for node in ast.walk(self.tree):
            if isinstance(node, ast.Constant) and isinstance(node.value, (str, bytes)) and len(node.value) > 200:
                value = node.value if isinstance(node.value, str) else node.value.decode('latin-1')
                self.blob(re.sub(r'\s+', '', value), node)

    def blob(self, text, node=None):
        if not BLOB.fullmatch(text):
            return
        try:
            data = base64.b64decode(text + '=' * (-len(text) % 4), altchars=b'-_' if '-' in text or '_' in text else None)
        except ValueError:
            return
        for wbits in (15, 31):
            try:
                data = zlib.decompressobj(wbits).decompress(data, 32 * 1024 * 1024)
                break
            except zlib.error:
                pass
        for magic, kind in MAGIC:
            if data.startswith(magic):
                if kind == 'dex' or (kind == 'zip' and b'classes.dex' in data):
                    self.add('info', 'android_code', node)
                elif kind in ('exe', 'elf'):
                    self.add('danger' if kind == 'exe' else 'warn', 'embedded_program', node, kind)
                return

    def obfuscation(self):
        names = [n.id for n in ast.walk(self.tree) if isinstance(n, ast.Name)]
        names += [n.name for n in ast.walk(self.tree) if isinstance(n, (ast.FunctionDef, ast.ClassDef))]
        if len(names) >= 20:
            odd = sum(bool(re.fullmatch(r'_*0x[0-9a-f]+|_+0x\w+|[Il1]{6,}|[O0]{6,}|_{4,}\w?', n)) for n in names)
            if odd * 3 > len(names):
                self.add('warn', 'obfuscated', None)

    def run(self):
        self.imports()
        for _ in range(12):
            self.changed = False
            self.walk('', self.tree.body)
            if not self.changed:
                break
        self.report = True
        self.walk('', self.tree.body)
        self.constants()
        self.blobs()
        self.obfuscation()
        levels = {f['level'] for f in self.found.values()}
        verdict = 'danger' if 'danger' in levels else 'warn' if 'warn' in levels else 'ok'
        return {
            'verdict': verdict,
            'findings': sorted(self.found.values(), key=lambda f: ('danger', 'warn', 'info').index(f['level'])),
            'hosts': sorted(self.hosts),
        }


ANDROID_UI = ('android.view', 'android.graphics', 'android.animation', 'androidx.', 'org.telegram.ui', 'com.google.android')
HOOKS = {'hook_method', 'hook_all_methods', 'hook_constructor', 'hook_all_constructors', 'hookMethod', 'hook_partial'}
UPDATE_HOOKS = {'on_update_hook', 'on_updates_hook'}


def abilities(tree, found, source):
    imports, calls, own = set(), set(), set()
    for node in ast.walk(tree):
        if isinstance(node, ast.Import):
            imports |= {item.name for item in node.names}
        elif isinstance(node, ast.ImportFrom) and node.module:
            imports |= {node.module + '.' + item.name for item in node.names}
        elif isinstance(node, ast.Call):
            target = node.func
            calls.add(target.attr if isinstance(target, ast.Attribute) else getattr(target, 'id', ''))
        elif isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef)):
            own.add(node.name)
    codes = {code for _, code in found}
    asked = []
    if 'on_send_message_hook' in own:
        asked.append('outgoing')
    if own & UPDATE_HOOKS or 'get_message' in calls:
        asked.append('incoming')
    if calls & MESSAGE_SEND or 'edit_message' in calls:
        asked.append('send')
    if 'network' in codes or any(item.startswith(('java.net', 'okhttp3')) for item in imports):
        asked.append('network')
    if calls & {'send_request', 'sendRequest'} or own & {'pre_request_hook', 'post_request_hook'}:
        asked.append('requests')
    reasons = []
    if 'android_code' in codes:
        reasons.append('android_code')
    if calls & HOOKS or own & {'before_hooked_method', 'after_hooked_method', 'replace_hooked_method'}:
        reasons.append('hooks')
    if any(item.startswith(ANDROID_UI) for item in imports) and imports - {'android.view.View', 'android.view.Gravity'}:
        reasons.append('android_ui')
    works = own & {'on_send_message_hook', 'on_update_hook', 'pre_request_hook', 'post_request_hook'} or 'add_menu_item' in calls
    desktop = 'full' if not reasons else 'part' if works else 'none'
    return {'permissions': asked, 'desktop': desktop, 'reasons': reasons}


def check(source):
    try:
        checker = Checker(source)
        result = checker.run()
        result.update(abilities(checker.tree, checker.found, source))
        result['isolate'] = result['verdict'] != 'ok' or ('info', 'internals') in checker.found
        return result
    except (SyntaxError, ValueError, RecursionError) as error:
        return {'verdict': 'unreadable', 'findings': [], 'hosts': [], 'permissions': [], 'desktop': 'none', 'reasons': [], 'error': str(error)}


if __name__ == '__main__':
    with open(sys.argv[1], encoding='utf-8-sig', errors='replace') as file:
        print(json.dumps(check(file.read()), ensure_ascii=False, indent=1))

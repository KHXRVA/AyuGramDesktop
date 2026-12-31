import datetime
import os
import re
import sys
import time
import types
import urllib.parse
import uuid

import yoru
from tl import JavaList

_known = {}
_stubs = {}


class Meta(type):
    def __getattr__(cls, name):
        if name.startswith('__'):
            raise AttributeError(name)
        return stub(cls.__dict__.get('_java', cls.__name__) + '.' + name)

    def __call__(cls, *args, **kwargs):
        if '_java' in cls.__dict__:
            raise yoru.NotOnDesktop(cls._java + ' works only on Android')
        return super().__call__(*args, **kwargs)


def stub(name):
    if name not in _stubs:
        _stubs[name] = Meta(name.rsplit('.', 1)[-1].rsplit('$', 1)[-1], (), {'_java': name})
    return _stubs[name]


def register(name):
    def wrap(value):
        _known[name] = value
        return value
    return wrap


def known(name):
    name = str(name).replace('$', '.')
    if name in _known:
        return _known[name]
    if name.startswith('org.telegram.tgnet.') or name.startswith('org.telegram.tlgen.'):
        return tl_class(name)
    return None


def tl_class(name):
    import tl
    short = name.rsplit('.', 1)[-1]
    if short.startswith(('TL_', 'TLMethod_', 'TLGen_')):
        return tl.class_for(short)
    return None


class JavaModule(types.ModuleType):
    def __getattr__(self, name):
        if name.startswith('__'):
            raise AttributeError(name)
        full = self.__name__ + '.' + name
        value = known(full)
        return stub(full) if value is None else value


def _jclass(name):
    value = known(name)
    return stub(str(name)) if value is None else value


register('java.jclass')(_jclass)
for _name in ('jint', 'jlong', 'jshort', 'jbyte'):
    register('java.' + _name)(int)
for _name in ('jfloat', 'jdouble'):
    register('java.' + _name)(float)
register('java.jboolean')(bool)
register('java.jchar')(str)
register('java.cast')(lambda kind, value: value)
register('java.jarray')(lambda kind: (lambda values: list(values) if not isinstance(values, int) else [0] * values))


@register('java.dynamic_proxy')
def dynamic_proxy(*interfaces):
    return type('Proxy', (), {'__init__': lambda self, *args, **kwargs: None})


register('java.static_proxy')(dynamic_proxy)


def _boxed(name, kind, **values):
    def value_of(value, *args):
        return kind(value)
    made = type(name, (kind,), {
        'valueOf': staticmethod(value_of), 'parseInt': staticmethod(int), 'parseLong': staticmethod(int),
        'intValue': lambda self: int(self), 'longValue': lambda self: int(self), 'TYPE': kind, **values})
    register('java.lang.' + name)(made)


_boxed('Integer', int, MAX_VALUE=2147483647, MIN_VALUE=-2147483648)
_boxed('Long', int, MAX_VALUE=9223372036854775807, MIN_VALUE=-9223372036854775808)
_boxed('Float', float)
_boxed('Double', float)


@register('java.lang.Boolean')
class Boolean:
    TRUE = True
    FALSE = False
    TYPE = bool

    def __new__(cls, value=False):
        return bool(value)

    valueOf = parseBoolean = staticmethod(lambda value: value is True or str(value).lower() == 'true')


@register('java.lang.String')
class String(str):
    valueOf = staticmethod(str)
    format = staticmethod(lambda pattern, *args: str(pattern) % args if args else str(pattern))


register('java.lang.CharSequence')(str)
register('java.lang.Object')(object)
for _name in ('Exception', 'Throwable', 'RuntimeException'):
    register('java.lang.' + _name)(Exception)
register('java.lang.Runnable')(type('Runnable', (), {'run': lambda self: None}))


@register('java.lang.Math')
class Math:
    min, max, abs, round = map(staticmethod, (min, max, abs, round))


@register('java.lang.System')
class System:
    currentTimeMillis = staticmethod(lambda: int(time.time() * 1000))
    nanoTime = staticmethod(time.perf_counter_ns)
    getProperty = staticmethod(lambda name, default=None: default)


@register('java.lang.Thread')
class Thread:
    def __init__(self, target=None, *args):
        self.target = getattr(target, 'run', target)

    def start(self):
        yoru.run_background(self.target)

    sleep = staticmethod(lambda value: time.sleep(value / 1000))


register('java.util.ArrayList')(JavaList)
register('java.util.LinkedList')(JavaList)
register('java.util.List')(JavaList)
register('java.util.Arrays')(type('Arrays', (), {'asList': staticmethod(lambda *items: JavaList(items[0] if len(items) == 1 and isinstance(items[0], (list, tuple)) else items))}))


@register('java.util.HashMap')
class HashMap(dict):
    def put(self, key, value):
        self[key] = value

    def containsKey(self, key):
        return key in self

    def remove(self, key):
        return self.pop(key, None)

    def size(self):
        return len(self)

    def keySet(self):
        return JavaList(self.keys())

    def entrySet(self):
        return JavaList(type('Entry', (), {'getKey': lambda s, k=k: k, 'getValue': lambda s, v=v: v})() for k, v in self.items())


register('java.util.LinkedHashMap')(HashMap)
register('java.util.Map')(HashMap)
register('java.util.HashSet')(set)


@register('java.util.UUID')
class UUID:
    randomUUID = staticmethod(uuid.uuid4)


@register('java.util.Random')
class Random:
    def nextInt(self, limit=2147483647):
        import random
        return random.randrange(limit)


@register('java.util.Locale')
class Locale:
    def __init__(self, language=None, *args):
        self._language = language or yoru.state.language

    getDefault = staticmethod(lambda *args: Locale())
    ENGLISH = US = ROOT = property(lambda self: Locale('en'))

    def getLanguage(self):
        return self._language

    def getCountry(self):
        return ''

    def toString(self):
        return self._language

    toLanguageTag = getDisplayLanguage = __str__ = toString


@register('java.util.Calendar')
class Calendar:
    YEAR, MONTH, DAY_OF_MONTH, DAY_OF_WEEK, HOUR, HOUR_OF_DAY, MINUTE, SECOND, MILLISECOND = 1, 2, 5, 7, 10, 11, 12, 13, 14

    def __init__(self):
        self.value = datetime.datetime.now()

    getInstance = staticmethod(lambda *args: Calendar())

    def get(self, field):
        now = self.value
        return {
            1: now.year, 2: now.month - 1, 5: now.day, 7: now.isoweekday() % 7 + 1, 10: now.hour % 12,
            11: now.hour, 12: now.minute, 13: now.second, 14: now.microsecond // 1000}[field]

    def getTimeInMillis(self):
        return int(self.value.timestamp() * 1000)

    def setTimeInMillis(self, value):
        self.value = datetime.datetime.fromtimestamp(value / 1000)


@register('java.io.File')
class File:
    def __init__(self, parent, child=None):
        parent = parent.path if isinstance(parent, File) else str(parent)
        self.path = os.path.join(parent, str(child)) if child is not None else parent

    separator = os.sep

    def exists(self):
        return os.path.exists(self.path)

    def mkdirs(self):
        os.makedirs(self.path, exist_ok=True)
        return True

    mkdir = mkdirs

    def delete(self):
        try:
            os.remove(self.path)
            return True
        except OSError:
            return False

    def getName(self):
        return os.path.basename(self.path)

    def length(self):
        return os.path.getsize(self.path) if self.exists() else 0

    def isDirectory(self):
        return os.path.isdir(self.path)

    def isFile(self):
        return os.path.isfile(self.path)

    def getParentFile(self):
        return File(os.path.dirname(self.path))

    def listFiles(self):
        return [File(self.path, name) for name in os.listdir(self.path)] if self.isDirectory() else []

    def getAbsolutePath(self):
        return self.path

    getPath = getCanonicalPath = toString = __str__ = __fspath__ = getAbsolutePath


@register('android.net.Uri')
class Uri:
    def __init__(self, text):
        self.text = str(text)

    parse = staticmethod(lambda text: Uri(text))
    encode = staticmethod(lambda text, *args: urllib.parse.quote(str(text), safe=''))
    decode = staticmethod(urllib.parse.unquote)

    def getHost(self):
        return urllib.parse.urlsplit(self.text).hostname

    def getScheme(self):
        return urllib.parse.urlsplit(self.text).scheme

    def getPath(self):
        return urllib.parse.urlsplit(self.text).path

    def getQueryParameter(self, name):
        return (urllib.parse.parse_qs(urllib.parse.urlsplit(self.text).query).get(name) or [None])[0]

    def toString(self):
        return self.text

    __str__ = toString


@register('android.content.Intent')
class Intent:
    ACTION_VIEW = 'android.intent.action.VIEW'
    ACTION_SEND = 'android.intent.action.SEND'
    FLAG_ACTIVITY_NEW_TASK = 268435456

    def __init__(self, action=None, data=None):
        self.action = action
        self.data = data

    @property
    def url(self):
        return str(self.data) if self.action == self.ACTION_VIEW and self.data is not None else None

    def setData(self, data):
        self.data = data
        return self

    def addFlags(self, *args):
        return self

    setFlags = setType = putExtra = addCategory = addFlags


class _Version:
    SDK_INT = 34
    RELEASE = '14'


@register('android.os.Build')
class Build:
    VERSION = _Version
    MODEL = 'Desktop'
    MANUFACTURER = BRAND = 'Yoru'
    DEVICE = PRODUCT = 'desktop'


register('android.os.Build.VERSION')(_Version)


@register('android.os.Looper')
class Looper:
    getMainLooper = staticmethod(lambda: None)
    myLooper = staticmethod(lambda: None)


@register('android.os.Handler')
class Handler:
    def __init__(self, *args):
        pass

    def post(self, function):
        yoru.run_ui(getattr(function, 'run', function))
        return True

    def postDelayed(self, function, delay):
        yoru.run_ui(getattr(function, 'run', function), delay)
        return True


@register('android.os.Environment')
class Environment:
    DIRECTORY_DOWNLOADS = 'Download'
    DIRECTORY_DOCUMENTS = 'Documents'
    DIRECTORY_PICTURES = 'Pictures'
    DIRECTORY_MUSIC = 'Music'
    DIRECTORY_MOVIES = 'Movies'

    @staticmethod
    def getExternalStoragePublicDirectory(name):
        path = File(yoru.state.data_dir, name)
        path.mkdirs()
        return path

    getExternalStorageDirectory = staticmethod(lambda: File(yoru.state.data_dir))


@register('android.text.TextUtils')
class TextUtils:
    isEmpty = staticmethod(lambda text: not text)
    equals = staticmethod(lambda a, b: a == b)
    join = staticmethod(lambda mark, items: str(mark).join(map(str, items)))


@register('android.text.InputType')
class InputType:
    TYPE_CLASS_TEXT = 1
    TYPE_CLASS_NUMBER = 2
    TYPE_TEXT_FLAG_MULTI_LINE = 131072
    TYPE_TEXT_VARIATION_PASSWORD = 128


@register('android.util.Log')
class Log:
    i = d = v = staticmethod(lambda tag, text, *args: yoru.log('%s: %s' % (tag, text)))
    w = staticmethod(lambda tag, text, *args: yoru.log('%s: %s' % (tag, text), 'warning'))
    e = staticmethod(lambda tag, text, *args: yoru.log('%s: %s' % (tag, text), 'error'))


@register('android.widget.Toast')
class Toast:
    LENGTH_SHORT, LENGTH_LONG = 0, 1

    def __init__(self, text=''):
        self.text = text

    makeText = staticmethod(lambda context, text, *args: Toast(str(text)))

    def show(self):
        yoru.post('toast', kind='info', text=self.text, button='', callback=0, duration=0)


class _View:
    def __init__(self, *args):
        self._text = ''
        self._hint = ''
        self._children = []

    def setText(self, text, *args):
        self._text = str(text)

    def getText(self):
        return self._text

    def setHint(self, text):
        self._hint = str(text)

    def addView(self, view, *args):
        self._children.append(view)

    def _editable(self):
        return [self] if isinstance(self, EditText) else [item for child in self._children for item in child._editable()]

    def dialog_fields(self):
        labels = []

        def collect(view):
            if isinstance(view, TextView) and not isinstance(view, EditText) and view._text:
                labels.append(view._text)
            for child in view._children:
                collect(child)
        collect(self)
        return {'labels': labels, 'inputs': [{'text': item._text, 'hint': item._hint} for item in self._editable()]}

    def dialog_text(self, value):
        for item, text in zip(self._editable(), value or []):
            item._text = text

    def __getattr__(self, name):
        if name.startswith(('set', 'request', 'add')):
            return lambda *args, **kwargs: None
        raise AttributeError(name)


@register('android.view.View')
class View(_View):
    VISIBLE, INVISIBLE, GONE = 0, 4, 8


@register('android.widget.TextView')
class TextView(_View):
    pass


@register('android.widget.EditText')
class EditText(TextView):
    pass


@register('android.widget.LinearLayout')
class LinearLayout(_View):
    HORIZONTAL, VERTICAL = 0, 1

    class LayoutParams:
        MATCH_PARENT, WRAP_CONTENT = -1, -2

        def __init__(self, *args):
            pass

        def setMargins(self, *args):
            pass


for _name in ('android.widget.FrameLayout', 'android.widget.ScrollView'):
    register(_name)(type(_name.rsplit('.', 1)[-1], (LinearLayout,), {}))


@register('android.view.Gravity')
class Gravity:
    CENTER, CENTER_VERTICAL, CENTER_HORIZONTAL, LEFT, RIGHT, TOP, BOTTOM, START, END = 17, 16, 1, 3, 5, 48, 80, 8388611, 8388613


class _Resources:
    def __getattr__(self, name):
        if name.startswith('__'):
            raise AttributeError(name)
        return 0


@register('org.telegram.messenger.R')
class R:
    raw = drawable = string = id = color = layout = _Resources()


@register('org.telegram.messenger.ApplicationLoader')
class ApplicationLoader:
    isNetworkOnline = staticmethod(lambda: True)


@register('org.telegram.messenger.AndroidUtilities')
class AndroidUtilities:
    density = 1.0
    dp = dpf2 = staticmethod(lambda value: int(value))

    @staticmethod
    def runOnUIThread(function, delay=0):
        yoru.run_ui(getattr(function, 'run', function), delay)

    @staticmethod
    def addToClipboard(text):
        yoru.post('copy', text=str(text))
        return True

    formatFileSize = staticmethod(lambda size, *args: '%.1f MB' % (size / 1048576) if size >= 1048576 else '%.1f KB' % (size / 1024))


class _LocaleInfo:
    @property
    def shortName(self):
        return yoru.state.language

    pluralLangCode = baseLangCode = shortName

    def getLangCode(self):
        return yoru.state.language


@register('org.telegram.messenger.LocaleController')
class LocaleController:
    getInstance = staticmethod(lambda: LocaleController())
    getString = staticmethod(lambda name, *args: str(args[0] if args and isinstance(args[0], str) else name))
    isRTL = False

    def getCurrentLocale(self):
        return Locale()

    def getCurrentLocaleInfo(self):
        return _LocaleInfo()


class _UserConfigMeta(type):
    @property
    def selectedAccount(cls):
        return yoru.state.active


class _UserConfig(metaclass=_UserConfigMeta):
    MAX_ACCOUNT_COUNT = 100

    @staticmethod
    def getInstance(account=None):
        import client_utils
        return client_utils.UserConfig(account)

    @staticmethod
    def getActivatedAccountsCount():
        return len(yoru.state.accounts)


register('org.telegram.messenger.UserConfig')(_UserConfig)


@register('org.telegram.messenger.DialogObject')
class DialogObject:
    isUserDialog = staticmethod(lambda value: value > 0)
    isChatDialog = staticmethod(lambda value: value < 0)
    isEncryptedDialog = staticmethod(lambda value: False)


@register('com.exteragram.messenger.plugins.PluginsController')
class PluginsController:
    getInstance = staticmethod(lambda: PluginsController())
    isPlugin = staticmethod(lambda message: str(message.getDocumentName()).lower().endswith('.plugin'))

    @staticmethod
    def openPluginSettings(*args):
        yoru.post('open_settings')

    @property
    def plugins(self):
        return HashMap({yoru.state.plugin_id: yoru.state.plugin})


def _lazy(java, attribute):
    def getter(*args):
        import client_utils
        kind = getattr(client_utils, attribute)
        return kind(*args)
    holder = type(attribute, (), {'getInstance': staticmethod(getter)})
    if attribute == 'SendMessagesHelper':
        import client_utils
        holder.SendMessageParams = client_utils.SendMessageParams
    register(java)(holder)


def _late():
    import client_utils
    import messages
    ApplicationLoader.applicationContext = client_utils._context
    register('org.telegram.messenger.MessageObject')(messages.MessageObject)
    register('org.telegram.messenger.SendMessagesHelper.SendMessageParams')(client_utils.SendMessageParams)
    for name in ('MessagesController', 'SendMessagesHelper'):
        _lazy('org.telegram.messenger.' + name, name)
    _lazy('org.telegram.tgnet.ConnectionsManager', 'ConnectionsManager')
    register('org.telegram.tgnet.RequestDelegate')(type('RequestDelegate', (), {}))


class _TL:
    def __getattr__(self, name):
        if name.startswith('__'):
            raise AttributeError(name)
        import tl
        if name in ('User', 'Chat', 'Message', 'Document'):
            import messages
            return {'User': messages.User, 'Chat': messages.Chat, 'Document': messages.Document}.get(name, tl.class_for('TL_message'))
        if name.startswith('TL_'):
            return tl.class_for(name)
        return stub('org.telegram.tgnet.TLRPC.' + name)


register('org.telegram.tgnet.TLRPC')(_TL())
register('org.telegram.tgnet.TLObject')(__import__('tl').TLObject)
_late()

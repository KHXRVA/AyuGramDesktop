import os

import yoru
from messages import MessageObject, make_peer
from text_entities import from_plain, parse, to_plain
from tl import JavaList

STAGE_QUEUE = 'stageQueue'
GLOBAL_QUEUE = 'globalQueue'
CACHE_CLEAR_QUEUE = 'cacheClearQueue'
SEARCH_QUEUE = 'searchQueue'
PHONE_BOOK_QUEUE = 'phoneBookQueue'
THEME_QUEUE = 'themeQueue'
EXTERNAL_NETWORK_QUEUE = 'externalNetworkQueue'
PLUGINS_QUEUE = 'pluginsQueue'


class _Queue:
    def postRunnable(self, function, delay=0):
        return run_on_queue(getattr(function, 'run', function), PLUGINS_QUEUE, delay)


def run_on_queue(fn, queue_name=PLUGINS_QUEUE, delay=0):
    return yoru.run_background(fn, delay)


def get_queue_by_name(name):
    return _Queue()


class SendMessageParams:
    _defaults = {
        'message': None, 'caption': None, 'peer': 0, 'entities': None, 'replyToMsg': None, 'replyToTopMsg': None,
        'photo': None, 'document': None, 'path': None, 'notify': True, 'scheduleDate': 0, 'params': None,
        'webPage': None, 'searchLinks': True, 'hasMediaSpoilers': False, 'replyMarkup': None, 'ttl': 0,
        'sendAnimationData': None, 'effect_id': 0, 'invert_media': False, 'mediaWebPage': None, 'replyQuote': None,
        'parentObject': None, 'user': None, 'game': None, 'poll': None, 'location': None, 'retryMessageObject': None,
    }

    def __init__(self, **values):
        self.__dict__.update(self._defaults)
        self.__dict__.update(values)

    @classmethod
    def from_client(cls, data):
        result = cls(message=data.get('message', ''), peer=data.get('peer', 0))
        result.entities = JavaList(from_plain(data.get('entities')))
        if data.get('reply_to'):
            result.replyToMsg = MessageObject(data['reply_to'])
        return result

    @classmethod
    def of(cls, *args, **values):
        result = cls(**values)
        for item in args:
            if isinstance(item, str) and result.message is None:
                result.message = item
            elif isinstance(item, int) and not isinstance(item, bool) and not result.peer:
                result.peer = item
            elif isinstance(item, MessageObject) and result.replyToMsg is None:
                result.replyToMsg = item
            elif isinstance(item, (list, tuple)) and result.entities is None:
                result.entities = item
        return result


def _message_id(value):
    if value is None:
        return 0
    if isinstance(value, int):
        return value
    return value.getId() if hasattr(value, 'getId') else int(getattr(value, 'id', 0) or 0)


def _account(account):
    return yoru.state.active if account is None else int(account)


def send_message(params, parse_mode=None, account=None):
    values = dict(params) if isinstance(params, dict) else dict(vars(params))
    path = values.get('path') or ''
    text = values.get('caption') if values.get('caption') is not None else values.get('message')
    text = '' if text is None else str(text)
    entities = to_plain(values.get('entities'))
    if parse_mode:
        parsed = parse(text, parse_mode)
        text, entities = parsed.text, to_plain(parsed.entities)
    yoru.post(
        'send', account=_account(account), peer=int(values.get('peer') or 0), message=text, entities=entities,
        reply_to=_message_id(values.get('replyToMsg') or values.get('replyToTopMsg')), path=str(path),
        kind=values.get('_kind', 'document'), silent=not values.get('notify', True),
        date=int(values.get('scheduleDate') or 0))


def _send(peer_id, kind=None, path='', text='', parse_mode=None, account=None, **values):
    params = {'peer': peer_id, 'message': text, 'path': path, '_kind': kind}
    params.update(values)
    send_message(params, parse_mode, account)


def send_text(peer_id, text, parse_mode=None, account=None, **values):
    _send(peer_id, text=text, parse_mode=parse_mode, account=account, **values)


def send_document(peer_id, path, caption=None, parse_mode=None, account=None, **values):
    _send(peer_id, 'document', path, caption or '', parse_mode, account, **values)


def send_photo(peer_id, path, caption=None, high_quality=False, parse_mode=None, account=None, **values):
    _send(peer_id, 'photo', path, caption or '', parse_mode, account, **values)


def send_video(peer_id, path, caption=None, parse_mode=None, account=None, **values):
    _send(peer_id, 'photo', path, caption or '', parse_mode, account, **values)


def send_audio(peer_id, path, caption=None, parse_mode=None, account=None, **values):
    _send(peer_id, 'document', path, caption or '', parse_mode, account, **values)


def edit_message(message_obj, text=None, file_path=None, parse_mode=None, with_spoiler=False, account=None, **values):
    if file_path:
        raise yoru.NotOnDesktop('Replacing media in a message is not supported on desktop yet')
    parsed = parse(text or '', parse_mode)
    yoru.post(
        'edit', account=_account(account), peer=message_obj.getDialogId(), id=message_obj.getId(),
        message=parsed.text, entities=to_plain(parsed.entities))


def send_request(request, fn=None, account=None, **values):
    import tl
    callback = getattr(fn, 'run', fn)
    return yoru.ask('request', account=_account(account), data=tl.encode(request), callback=yoru.callback(callback))


class RequestCallback:
    def __init__(self, fn):
        self.run = fn

    def __call__(self, *args):
        return self.run(*args)


class Context:
    def startActivity(self, intent, *args):
        url = getattr(intent, 'url', None)
        if url:
            yoru.post('open_url', url=str(url))
        else:
            raise yoru.NotOnDesktop('startActivity')

    def getApplicationContext(self):
        return self

    def getPackageName(self):
        return 'com.yoru.desktop'

    def getExternalCacheDir(self):
        from java_bridge import File
        import file_utils
        return File(file_utils.get_cache_dir())

    getCacheDir = getFilesDir = getExternalCacheDir

    def getExternalFilesDir(self, *args):
        return self.getExternalCacheDir()

    def getClassLoader(self):
        return None

    def getSystemService(self, *args):
        raise yoru.NotOnDesktop('getSystemService')

    def __getattr__(self, name):
        if name.startswith('_'):
            raise AttributeError(name)
        raise yoru.NotOnDesktop('Context.' + name)


class Fragment:
    def getParentActivity(self):
        return _context

    def getContext(self):
        return _context

    def getDialogId(self):
        return yoru.ask('current_dialog') or 0

    def getCurrentAccount(self):
        return yoru.state.active

    def getCurrentUser(self):
        peer = make_peer(yoru.ask('peer', id=self.getDialogId()))
        return peer if hasattr(peer, 'first_name') else None

    def getCurrentChat(self):
        peer = make_peer(yoru.ask('peer', id=self.getDialogId()))
        return peer if hasattr(peer, 'title') else None

    def presentFragment(self, *args):
        yoru.log('presentFragment works only on Android', 'warning')
        return False

    def showDialog(self, dialog, *args):
        if hasattr(dialog, 'show'):
            dialog.show()

    def __getattr__(self, name):
        if name.startswith('_'):
            raise AttributeError(name)
        raise yoru.NotOnDesktop('Fragment.' + name)


_context = Context()
_fragment = Fragment()


def get_last_fragment():
    return _fragment


class UserConfig:
    MAX_ACCOUNT_COUNT = 100

    def __init__(self, account=None):
        self._account = account

    def _user(self):
        number = _account(self._account)
        for item in yoru.state.accounts:
            if item['index'] == number:
                return item['user']
        return {}

    @property
    def clientUserId(self):
        return self._user().get('id', 0)

    def getClientUserId(self):
        return self.clientUserId

    def getCurrentUser(self):
        return make_peer(self._user())

    def isClientActivated(self):
        return bool(self._user())

    def isPremium(self):
        return self._user().get('premium', False)

    def getClientPhone(self):
        return ''

    def saveConfig(self, *args):
        pass


class MessagesController:
    def __init__(self, account=None):
        self._account = account

    def _peer(self, number):
        return make_peer(yoru.ask('peer', id=int(number), account=_account(self._account)))

    def getUser(self, number):
        return self._peer(number)

    def getChat(self, number):
        return self._peer(-abs(int(number)))

    def getUserOrChat(self, number):
        return self._peer(number)

    def getInputPeer(self, value):
        return self._input(value, 'TL_inputPeer')

    def getInputUser(self, value):
        return self._input(value, 'TL_inputUser')

    def getInputChannel(self, value):
        number = value if isinstance(value, int) else getattr(value, 'id', 0)
        return self._input(-abs(int(number)), 'TL_inputChannel')

    def _input(self, value, kind):
        import tl
        if not isinstance(value, int):
            value = value.id if hasattr(value, 'first_name') else -abs(value.id)
        data = yoru.ask('input_peer', id=int(value), kind=kind, account=_account(self._account))
        return tl.decode(data)

    def openByUserName(self, name, *args):
        yoru.post('open_url', url='https://t.me/' + str(name).lstrip('@'))

    def getAllDialogs(self):
        result = JavaList()
        for number in yoru.ask('dialogs', account=_account(self._account)) or []:
            import tl
            result.append(tl.make('TL_dialog', id=number))
        return result

    def getDialogs(self, *args):
        return self.getAllDialogs()

    def __getattr__(self, name):
        if name.startswith('_'):
            raise AttributeError(name)
        raise yoru.NotOnDesktop('MessagesController.' + name)


class SendMessagesHelper:
    SendMessageParams = SendMessageParams

    def __init__(self, account=None):
        self._account = account

    def sendMessage(self, params, *args):
        if not isinstance(params, SendMessageParams):
            params = SendMessageParams.of(params, *args)
        send_message(params, account=self._account)


class ConnectionsManager:
    def __init__(self, account=None):
        self._account = account

    def sendRequest(self, request, delegate=None, *args):
        return send_request(request, delegate, account=self._account)

    def getCurrentTime(self):
        import time
        return int(time.time())


def get_message(peer_id, message_id, account=None):
    data = yoru.ask('message', peer=int(peer_id), id=int(message_id), account=_account(account))
    return MessageObject(data) if data else None


def get_user_config(account=None):
    return UserConfig(account)


def get_messages_controller(account=None):
    return MessagesController(account)


def get_send_messages_helper(account=None):
    return SendMessagesHelper(account)


def get_connections_manager(account=None):
    return ConnectionsManager(account)


def __getattr__(name):
    if name.startswith('get_'):
        def missing(*args, **kwargs):
            raise yoru.NotOnDesktop('client_utils.' + name)
        return missing
    raise AttributeError(name)

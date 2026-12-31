import tl
import yoru
from text_entities import from_plain


def _peer(dialog_id):
    dialog_id = int(dialog_id or 0)
    if dialog_id >= 0:
        return tl.make('TL_peerUser', user_id=dialog_id, chat_id=0, channel_id=0)
    chat = yoru.ask('peer', id=dialog_id) if dialog_id else None
    if chat and chat.get('channel'):
        return tl.make('TL_peerChannel', channel_id=-dialog_id, chat_id=0, user_id=0)
    return tl.make('TL_peerChat', chat_id=-dialog_id, channel_id=0, user_id=0)


class User:
    def __init__(self, data):
        self.id = data.get('id', 0)
        self.first_name = data.get('first_name', '')
        self.last_name = data.get('last_name', '')
        self.username = data.get('username') or None
        self.usernames = tl.JavaList()
        self.phone = None
        self.bot = data.get('bot', False)
        self.premium = data.get('premium', False)
        self.self = data.get('self', False)
        self.is_self = self.self
        self.contact = data.get('contact', False)
        self.access_hash = 0
        self.deleted = False
        self.status = None


class Chat:
    def __init__(self, data):
        self.id = abs(data.get('id', 0))
        self.title = data.get('title', '')
        self.username = data.get('username') or None
        self.usernames = tl.JavaList()
        self.megagroup = data.get('megagroup', False)
        self.broadcast = data.get('broadcast', False)
        self.participants_count = data.get('members', 0)
        self.creator = data.get('creator', False)
        self.access_hash = 0


def make_peer(data):
    if not data:
        return None
    return User(data) if data.get('id', 0) > 0 else Chat(data)


class Document:
    def __init__(self, data):
        self.id = data.get('id', 0)
        self.size = data.get('size', 0)
        self.mime_type = data.get('mime', '')
        self.file_name = data.get('name', '')
        self.file_name_fixed = self.file_name
        self.attributes = tl.JavaList([tl.make('TL_documentAttributeFilename', file_name=self.file_name)])
        if data.get('kind') == 'music':
            self.attributes.append(tl.make(
                'TL_documentAttributeAudio', title=data.get('title', ''), performer=data.get('performer', ''),
                duration=data.get('duration', 0), voice=False))


class MessageObject:
    def __init__(self, data):
        self._data = data
        owner = tl.make('TL_message')
        owner.id = data.get('id', 0)
        owner.message = data.get('text', '')
        owner.date = data.get('date', 0)
        owner.out = data.get('out', False)
        owner.dialog_id = data.get('dialog_id', 0)
        owner.entities = tl.JavaList(from_plain(data.get('entities')))
        owner.peer_id = _LazyPeer(owner.dialog_id)
        owner.from_id = _LazyPeer(data.get('sender_id', 0))
        owner.media = None
        owner.reply_to = None
        if data.get('reply_to'):
            owner.reply_to = tl.make('TL_messageReplyHeader', reply_to_msg_id=data['reply_to'])
        document = data.get('document')
        self._document = Document(document) if document else None
        if self._document:
            owner.media = tl.make('TL_messageMediaDocument')
            owner.media.document = self._document
        elif data.get('photo'):
            owner.media = tl.make('TL_messageMediaPhoto')
        self.messageOwner = owner
        self.messageText = data.get('text', '')
        self.caption = data.get('text', '') if owner.media else None
        self.currentAccount = data.get('account', 0)
        self.replyMessageObject = None
        self.type = 9 if document else 1 if data.get('photo') else 0

    def getId(self):
        return self._data.get('id', 0)

    def getRealId(self):
        return self.getId()

    def getDialogId(self):
        return self._data.get('dialog_id', 0)

    def getChatId(self):
        value = self.getDialogId()
        return -value if value < 0 else 0

    def getSenderId(self):
        return self._data.get('sender_id', 0)

    def getFromChatId(self):
        return self.getSenderId()

    def isOut(self):
        return self._data.get('out', False)

    def isOutOwner(self):
        return self.isOut()

    def getDocument(self):
        return self._document

    def getDocumentName(self):
        return self._document.file_name if self._document else ''

    def getMimeType(self):
        return self._document.mime_type if self._document else ''

    def getSize(self):
        return self._document.size if self._document else 0

    def _kind(self, name):
        return (self._data.get('document') or {}).get('kind') == name

    def isMusic(self):
        return self._kind('music')

    def isVoice(self):
        return self._kind('voice')

    def isVideo(self):
        return self._kind('video')

    def isRoundVideo(self):
        return self._kind('round')

    def isSticker(self):
        return self._kind('sticker')

    isAnimatedSticker = isAnyKindOfSticker = isSticker

    def isGif(self):
        return self._kind('gif')

    def isDocument(self):
        return self._document is not None

    def isPhoto(self):
        return bool(self._data.get('photo'))

    def isReply(self):
        return bool(self._data.get('reply_to'))

    def getReplyMsgId(self):
        return self._data.get('reply_to', 0)

    def getMusicTitle(self, *args):
        return (self._data.get('document') or {}).get('title', '')

    def getMusicAuthor(self, *args):
        return (self._data.get('document') or {}).get('performer', '')

    def getDuration(self):
        return (self._data.get('document') or {}).get('duration', 0)


class _LazyPeer:
    def __init__(self, dialog_id):
        self._dialog_id = dialog_id

    def __getattr__(self, name):
        if name.startswith('_'):
            raise AttributeError(name)
        value = _peer(self._dialog_id)
        return getattr(value, name)


def make_context(data):
    from client_utils import get_last_fragment
    result = {'account': data.get('account', 0), 'fragment': get_last_fragment(), 'context': get_last_fragment().getParentActivity()}
    dialog_id = data.get('dialog_id')
    if dialog_id:
        result['dialog_id'] = dialog_id
    if data.get('message'):
        result['message'] = MessageObject(data['message'])
        result['groupedMessages'] = None
    peer = make_peer(data.get('peer'))
    if isinstance(peer, User):
        result['user'] = peer
        result['userId'] = peer.id
    elif peer:
        result['chat'] = peer
        result['chatId'] = peer.id
    return result

import html as html_module
import re
from dataclasses import dataclass
from enum import Enum
from html.parser import HTMLParser
from typing import List, Optional


class TLEntityType(Enum):
    BOLD = 'bold'
    ITALIC = 'italic'
    UNDERLINE = 'underline'
    STRIKETHROUGH = 'strike'
    SPOILER = 'spoiler'
    CODE = 'code'
    PRE = 'pre'
    TEXT_LINK = 'text_url'
    BLOCKQUOTE = 'blockquote'
    CUSTOM_EMOJI = 'custom_emoji'


KINDS = {
    'bold': 'TL_messageEntityBold',
    'italic': 'TL_messageEntityItalic',
    'underline': 'TL_messageEntityUnderline',
    'strike': 'TL_messageEntityStrike',
    'spoiler': 'TL_messageEntitySpoiler',
    'code': 'TL_messageEntityCode',
    'pre': 'TL_messageEntityPre',
    'text_url': 'TL_messageEntityTextUrl',
    'blockquote': 'TL_messageEntityBlockquote',
    'custom_emoji': 'TL_messageEntityCustomEmoji',
}
NAMES = {value: key for key, value in KINDS.items()}


@dataclass
class RawEntity:
    type: TLEntityType
    offset: int
    length: int
    language: Optional[str] = None
    url: Optional[str] = None
    document_id: Optional[int] = None
    collapsed: bool = False

    def to_tlrpc_object(self):
        import tl
        kind = self.type.value if isinstance(self.type, TLEntityType) else str(self.type)
        item = tl.make(KINDS[kind])
        item.offset, item.length = self.offset, self.length
        if self.url:
            item.url = self.url
        if self.language is not None or kind == 'pre':
            item.language = self.language or ''
        if self.document_id:
            item.document_id = self.document_id
        item.collapsed = self.collapsed
        return item


@dataclass
class ParsedMessage:
    text: str
    entities: List[RawEntity]


def units(text):
    return len(text.encode('utf-16-le', 'surrogatepass')) // 2


def to_plain(entities):
    result = []
    for item in entities or []:
        if isinstance(item, RawEntity):
            item = item.to_tlrpc_object()
        kind = NAMES.get(type(item).__name__)
        if not kind:
            continue
        data = getattr(item, 'url', None) or getattr(item, 'language', None) or getattr(item, 'document_id', None) or ''
        result.append({
            'type': kind, 'offset': int(item.offset or 0), 'length': int(item.length or 0),
            'data': str(data), 'collapsed': bool(getattr(item, 'collapsed', False))})
    return result


def from_plain(entities):
    result = []
    for item in entities or []:
        if item['type'] in KINDS:
            raw = RawEntity(TLEntityType(item['type']), item['offset'], item['length'], collapsed=item.get('collapsed', False))
            data = item.get('data') or None
            if item['type'] == 'text_url':
                raw.url = data
            elif item['type'] == 'pre':
                raw.language = data
            elif item['type'] == 'custom_emoji':
                raw.document_id = int(data or 0)
            result.append(raw.to_tlrpc_object())
    return result


MARKS = (
    ('**', TLEntityType.BOLD), ('*', TLEntityType.BOLD), ('__', TLEntityType.UNDERLINE),
    ('_', TLEntityType.ITALIC), ('~~', TLEntityType.STRIKETHROUGH), ('~', TLEntityType.STRIKETHROUGH),
    ('||', TLEntityType.SPOILER),
)
LINK = re.compile(r'(!?)\[((?:\\.|[^\]\\])+)\]\(([^)\s]+)\)')
SPECIAL = '_*[]()~`>#+-=|{}.!\\'


def parse_markdown(text):
    text = str(text)
    output, entities, opened = [], [], {}
    position = index = 0

    def push(value):
        nonlocal position
        output.append(value)
        position += units(value)

    while index < len(text):
        char = text[index]
        if char == '\\' and index + 1 < len(text) and text[index + 1] in SPECIAL:
            push(text[index + 1])
            index += 2
            continue
        if text.startswith('```', index):
            end = text.find('```', index + 3)
            if end > 0:
                body, language = text[index + 3:end], ''
                first, line, rest = body.partition('\n')
                if line and re.fullmatch(r'[\w+#-]*', first):
                    language, body = first, rest
                body = body.rstrip('\n')
                start = position
                push(body)
                if position > start:
                    entities.append(RawEntity(TLEntityType.PRE, start, position - start, language=language))
                index = end + 3
                continue
        if char == '`':
            end = text.find('`', index + 1)
            if end > index + 1:
                start = position
                push(text[index + 1:end])
                entities.append(RawEntity(TLEntityType.CODE, start, position - start))
                index = end + 1
                continue
        link = LINK.match(text, index)
        if link:
            inner = parse_markdown(link.group(2))
            start = position
            push(inner.text)
            for item in inner.entities:
                item.offset += start
                entities.append(item)
            url = link.group(3)
            emoji = re.search(r'(?:tg://emoji\?id=)?(\d+)$', url) if link.group(1) else None
            if emoji:
                entities.append(RawEntity(TLEntityType.CUSTOM_EMOJI, start, position - start, document_id=int(emoji.group(1))))
            else:
                entities.append(RawEntity(TLEntityType.TEXT_LINK, start, position - start, url=url))
            index = link.end()
            continue
        for mark, kind in MARKS:
            if not text.startswith(mark, index):
                continue
            if mark in opened:
                start = opened.pop(mark)
                if position > start:
                    entities.append(RawEntity(kind, start, position - start))
            elif text.find(mark, index + len(mark)) > 0:
                opened[mark] = position
            else:
                continue
            index += len(mark)
            break
        else:
            push(char)
            index += 1
    entities.sort(key=lambda item: (item.offset, -item.length))
    return ParsedMessage(''.join(output), entities)


class _Html(HTMLParser):
    TAGS = {
        'b': 'BOLD', 'strong': 'BOLD', 'i': 'ITALIC', 'em': 'ITALIC', 'u': 'UNDERLINE', 'ins': 'UNDERLINE',
        's': 'STRIKETHROUGH', 'del': 'STRIKETHROUGH', 'strike': 'STRIKETHROUGH', 'code': 'CODE', 'pre': 'PRE',
        'a': 'TEXT_LINK', 'spoiler': 'SPOILER', 'tg-spoiler': 'SPOILER', 'blockquote': 'BLOCKQUOTE',
        'emoji': 'CUSTOM_EMOJI', 'tg-emoji': 'CUSTOM_EMOJI',
    }

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.output, self.entities, self.stack, self.position = [], [], [], 0

    def handle_starttag(self, tag, attrs):
        if tag == 'br':
            self.handle_data('\n')
        elif tag in self.TAGS:
            self.stack.append((tag, self.position, dict(attrs)))

    def handle_endtag(self, tag):
        for index in range(len(self.stack) - 1, -1, -1):
            if self.stack[index][0] == tag:
                _, start, attrs = self.stack.pop(index)
                if self.position > start:
                    emoji = attrs.get('id') or attrs.get('emoji-id') or attrs.get('document_id') or '0'
                    self.entities.append(RawEntity(
                        TLEntityType[self.TAGS[tag]], start, self.position - start, url=attrs.get('href'),
                        language=attrs.get('lang') or attrs.get('language'), collapsed='expandable' in attrs,
                        document_id=int(emoji) if emoji.isdigit() and int(emoji) else None))
                break

    def handle_data(self, data):
        self.output.append(data)
        self.position += units(data)


def parse_html(text):
    parser = _Html()
    parser.feed(str(text))
    parser.close()
    parser.entities.sort(key=lambda item: (item.offset, -item.length))
    return ParsedMessage(''.join(parser.output), parser.entities)


def parse(text, mode):
    mode = str(mode or '').lower()
    if mode == 'html':
        return parse_html(text)
    if mode in ('markdown', 'md', 'markdownv2'):
        return parse_markdown(text)
    if mode:
        raise ValueError('Unsupported parse_mode: ' + mode)
    return ParsedMessage(str(text), [])

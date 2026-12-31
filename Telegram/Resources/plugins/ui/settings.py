from dataclasses import dataclass, field
from typing import Any, Callable, List, Optional

import yoru


@dataclass
class Header:
    text: str = ''


@dataclass
class Divider:
    text: Optional[str] = None


@dataclass
class Switch:
    key: str
    text: str
    default: bool = False
    subtext: Optional[str] = None
    icon: Optional[str] = None
    on_change: Optional[Callable] = None
    on_long_click: Optional[Callable] = None
    link_alias: Optional[str] = None


@dataclass
class Selector:
    key: str
    text: str
    default: int = 0
    items: List[str] = field(default_factory=list)
    icon: Optional[str] = None
    on_change: Optional[Callable] = None
    on_long_click: Optional[Callable] = None
    link_alias: Optional[str] = None
    dialog: bool = False
    subtext: Optional[str] = None


@dataclass
class Input:
    key: str
    text: str
    default: str = ''
    subtext: Optional[str] = None
    icon: Optional[str] = None
    on_change: Optional[Callable] = None
    on_long_click: Optional[Callable] = None
    link_alias: Optional[str] = None


@dataclass
class EditText:
    key: str
    hint: str = ''
    default: str = ''
    multiline: bool = False
    max_length: int = 0
    mask: Optional[str] = None
    on_change: Optional[Callable] = None


@dataclass
class Text:
    text: str
    icon: Optional[str] = None
    accent: bool = False
    red: bool = False
    on_click: Optional[Callable] = None
    create_sub_fragment: Optional[Callable] = None
    on_long_click: Optional[Callable] = None
    link_alias: Optional[str] = None
    subtext: Optional[str] = None


@dataclass
class Custom:
    item: Any = None
    view: Any = None
    factory: Any = None
    factory_args: Any = None
    on_click: Optional[Callable] = None
    on_long_click: Optional[Callable] = None
    create_sub_fragment: Optional[Callable] = None
    link_alias: Optional[str] = None


class SimpleSettingFactory:
    def __init__(self, *args, **kwargs):
        self.instance = self
        self.java = self

    def __call__(self, *args, **kwargs):
        return Custom(factory=self)

    def release(self):
        pass


def serialize(items):
    result = []
    for item in items:
        kind = type(item).__name__
        if kind not in ('Header', 'Divider', 'Switch', 'Selector', 'Input', 'EditText', 'Text'):
            result.append({'type': 'Unsupported'})
            continue
        row = {
            'type': kind,
            'text': str(getattr(item, 'text', None) or getattr(item, 'hint', None) or ''),
            'subtext': str(getattr(item, 'subtext', None) or ''),
        }
        if hasattr(item, 'key'):
            value = yoru.state.settings.get(item.key)
            value = item.default if value is None else value
            row['key'] = item.key
            row['value'] = bool(value) if kind == 'Switch' else int(value or 0) if kind == 'Selector' else str('' if value is None else value)
            row['change'] = yoru.callback(item.on_change)
        if kind == 'Selector':
            row['items'] = [str(value) for value in item.items]
        if kind == 'EditText':
            row['multiline'] = bool(item.multiline)
            row['max'] = int(item.max_length or 0)
        if kind == 'Text':
            row['red'] = bool(item.red)
            row['accent'] = bool(item.accent)
            row['click'] = yoru.callback(item.on_click)
            row['page'] = yoru.callback(item.create_sub_fragment)
        result.append(row)
    return result

from dataclasses import dataclass
from enum import Enum
from typing import Any, Callable, Dict, List, Optional

import yoru
from log_utils import get_logger


class HookStrategy(Enum):
    DEFAULT = 'DEFAULT'
    CANCEL = 'CANCEL'
    MODIFY = 'MODIFY'
    MODIFY_FINAL = 'MODIFY_FINAL'


@dataclass
class HookResult:
    strategy: HookStrategy = HookStrategy.DEFAULT
    request: Any = None
    response: Any = None
    error: Any = None
    update: Any = None
    updates: Any = None
    params: Any = None


class AppEvent(Enum):
    START = 'START'
    STOP = 'STOP'
    PAUSE = 'PAUSE'
    RESUME = 'RESUME'


class MenuItemType(Enum):
    MESSAGE_CONTEXT_MENU = 'MESSAGE_CONTEXT_MENU'
    DRAWER_MENU = 'DRAWER_MENU'
    MAIN_MENU = 'MAIN_MENU'
    CHAT_ACTION_MENU = 'CHAT_ACTION_MENU'
    PROFILE_ACTION_MENU = 'PROFILE_ACTION_MENU'


@dataclass
class MenuItemData:
    menu_type: MenuItemType
    text: str
    on_click: Callable[[Dict[str, Any]], None]
    item_id: Optional[str] = None
    icon: Optional[str] = None
    subtext: Optional[str] = None
    condition: Optional[str] = None
    priority: int = 0
    on_long_click: Optional[Callable[[Dict[str, Any]], None]] = None


class IntentHookType(Enum):
    BEFORE = 'BEFORE'
    AFTER = 'AFTER'


class MethodHook:
    def before_hooked_method(self, param):
        pass

    def after_hooked_method(self, param):
        pass


class MethodReplacement(MethodHook):
    def replace_hooked_method(self, param):
        pass


class BaseHook(MethodHook):
    def __init__(self, *args, **kwargs):
        pass


class HookFilter:
    def __init__(self, *args, **kwargs):
        pass

    def __getattr__(self, name):
        return lambda *args, **kwargs: HookFilter()


def hook_filters(*args, **kwargs):
    return lambda function: function


class Cleanup:
    def __init__(self, owner, function):
        self.owner = owner
        self.function = function

    def cancel(self):
        if self in self.owner._cleanups:
            self.owner._cleanups.remove(self)
            self.function()


class BasePlugin:
    def prepare(self, module):
        fields = vars(module)
        self.id = fields.get('__id__', yoru.state.plugin_id)
        self.name = fields.get('__name__', self.id)
        self.description = fields.get('__description__', '')
        self.author = fields.get('__author__', '')
        self.version = fields.get('__version__', '1.0')
        self.icon = fields.get('__icon__', '')
        self.enabled = True
        self.initialized = True
        self.error_message = None
        self.stop_event = yoru.stop_event
        self.logger = get_logger(self.id)
        self._cleanups = []
        self._hooks = {}
        self._menu = {}

    def __init__(self):
        pass

    def getName(self):
        return self.name

    def getId(self):
        return self.id

    def isEnabled(self):
        return self.enabled

    def setError(self, error):
        self.error_message = error
        if error:
            yoru.log(error, 'error')

    def hasError(self):
        return bool(self.error_message)

    def has_settings(self):
        return type(self).create_settings is not BasePlugin.create_settings

    def finish(self):
        try:
            self.on_plugin_unload()
        except Exception:
            yoru.log_exception('on_plugin_unload')
        for item in list(self._cleanups):
            try:
                item.cancel()
            except Exception:
                yoru.log_exception('cleanup')

    def on_plugin_load(self):
        pass

    def on_plugin_unload(self):
        pass

    def on_app_event(self, event_type):
        pass

    def create_settings(self) -> List[Any]:
        return []

    def on_send_message_hook(self, account, params) -> HookResult:
        return HookResult()

    def pre_request_hook(self, request_name, account, request) -> HookResult:
        return HookResult()

    def post_request_hook(self, request_name, account, response, error) -> HookResult:
        return HookResult()

    def on_update_hook(self, update_name, account, update) -> HookResult:
        return HookResult()

    def on_updates_hook(self, container_name, account, updates) -> HookResult:
        return HookResult()

    def register_cleanup(self, callback):
        item = Cleanup(self, callback)
        self._cleanups.append(item)
        return item

    def log(self, message, *args):
        yoru.log(str(message) % args if args else message)

    def get_setting(self, key, default=None):
        value = yoru.state.settings.get(key)
        return default if value is None else value

    def set_setting(self, key, value, reload_settings=False):
        yoru.state.settings[key] = value
        yoru.post('set_setting', key=key, value=value, reload=bool(reload_settings))

    def export_settings(self):
        return dict(yoru.state.settings)

    def import_settings(self, settings, reload_settings=True):
        for key, value in dict(settings).items():
            self.set_setting(key, value)
        if reload_settings:
            yoru.post('reload_settings')

    def clear_settings(self):
        for key in list(yoru.state.settings):
            self.set_setting(key, None)
        yoru.state.settings.clear()

    def add_on_send_message_hook(self, priority=0):
        yoru.post('hook_send', priority=int(priority or 0))

    def add_hook(self, name, match_substring=False, priority=0):
        import tl
        self._hooks[name] = bool(match_substring)
        yoru.post('hook_tl', name=name, ids=tl.method_ids(name, match_substring), updates=tl.is_update(name, match_substring), priority=int(priority or 0))

    def remove_hook(self, name):
        if self._hooks.pop(name, None) is not None:
            yoru.post('unhook_tl', name=name)

    def wants_update(self, name):
        import tl
        return any(tl.same_name(name, hook, part) for hook, part in self._hooks.items())

    def add_menu_item(self, item):
        number = yoru.callback(item.on_click)
        key = item.item_id or 'menu_%d' % number
        self._menu[key] = item
        yoru.post(
            'add_menu_item', key=key, menu=getattr(item.menu_type, 'name', str(item.menu_type)),
            text=str(item.text), subtext=str(item.subtext or ''), icon=str(item.icon or ''),
            priority=int(item.priority or 0), callback=number)
        return key

    def remove_menu_item(self, item_id):
        self._menu.pop(item_id, None)
        yoru.post('remove_menu_item', key=item_id)
        return True

    def client(self, account=None):
        import client_utils
        return client_utils

    def _missing(self, name):
        yoru.log(name + ' works only on Android', 'warning')

    def hook_method(self, *args, **kwargs):
        self._missing('hook_method')
        return None

    hook_constructor = hook_method

    def hook_all_methods(self, *args, **kwargs):
        self._missing('hook_all_methods')
        return []

    def hook_all_constructors(self, *args, **kwargs):
        self._missing('hook_all_constructors')
        return []

    def unhook_method(self, *args, **kwargs):
        pass

    def add_file_hook(self, *args, **kwargs):
        self._missing('add_file_hook')

    def remove_file_hook(self, *args, **kwargs):
        pass

    def add_intent_hook(self, *args, **kwargs):
        self._missing('add_intent_hook')

    def remove_intent_hook(self, *args, **kwargs):
        pass

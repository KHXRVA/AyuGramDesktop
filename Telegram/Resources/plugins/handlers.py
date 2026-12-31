import os
import re
import sys

import yoru
from yoru import handler, state


def _hook_result(result, field):
    from base_plugin import HookResult, HookStrategy
    if not isinstance(result, HookResult):
        return None, None
    name = getattr(result.strategy, 'name', str(result.strategy))
    if name == 'DEFAULT':
        return None, None
    return name, getattr(result, field, None)


@handler('load')
def load(source, path, plugin_id, data_dir, settings, accounts, active, language, version, granted):
    from base_plugin import BasePlugin
    state.plugin_id = plugin_id
    state.data_dir = data_dir
    state.settings = settings or {}
    state.accounts = accounts
    state.active = active
    state.language = language
    state.version = version
    state.granted = set(granted)
    __context__.data_dir = data_dir
    os.makedirs(data_dir, exist_ok=True)
    local = os.path.join(data_dir, os.path.basename(path))
    with open(local, 'w', encoding='utf-8', newline='') as file:
        file.write(source)
    module = __context__.empty(plugin_id)
    module.__file__ = local
    sys.modules[plugin_id] = module
    title = re.search(r'''^__name__\s*=\s*["'](.+?)["']''', source, re.M)
    if title:
        sys.modules.setdefault(title.group(1), module)
    exec(compile(source, local, 'exec', dont_inherit=True), module.__dict__)
    found = [
        item for item in vars(module).values()
        if isinstance(item, type) and issubclass(item, BasePlugin) and item is not BasePlugin
    ]
    if not found:
        raise RuntimeError('No class based on BasePlugin was found')
    plugin = object.__new__(found[-1])
    plugin.prepare(module)
    state.plugin = plugin
    plugin.__init__()
    plugin.on_plugin_load()
    return {'settings': plugin.has_settings()}


@handler('unload')
def unload():
    yoru.stop_event.set()
    if state.plugin:
        state.plugin.finish()
    return True


@handler('send_hook')
def send_hook(account, params):
    from client_utils import SendMessageParams
    from text_entities import to_plain
    value = SendMessageParams.from_client(params)
    name, changed = _hook_result(state.plugin.on_send_message_hook(account, value), 'params')
    if name == 'CANCEL':
        return {'action': 'cancel'}
    if name not in ('MODIFY', 'MODIFY_FINAL'):
        return {'action': 'default'}
    changed = changed or value
    return {
        'action': 'modify',
        'final': name == 'MODIFY_FINAL',
        'message': str(changed.message or ''),
        'entities': to_plain(changed.entities),
    }


@handler('request_hook')
def request_hook(account, type, data):
    import tl
    request = tl.decode(data)
    name, changed = _hook_result(state.plugin.pre_request_hook(tl.name_of(type), account, request), 'request')
    if name == 'CANCEL':
        return {'action': 'cancel'}
    if name not in ('MODIFY', 'MODIFY_FINAL'):
        return {'action': 'default'}
    return {'action': 'modify', 'data': tl.encode(changed or request)}


@handler('response_hook')
def response_hook(account, method, data=None, error=None):
    import tl
    name = tl.name_of(method)
    response = tl.decode_result(method, data) if data else None
    state.plugin.post_request_hook(name, account, response, tl.Error(error) if error else None)


@handler('update')
def update(account, name, message):
    from messages import MessageObject
    import tl
    item = tl.make(name)
    item.message = MessageObject(message).messageOwner
    item.pts = item.pts_count = 0
    if state.plugin.wants_update(name):
        state.plugin.on_update_hook(name, account, item)


@handler('app_event')
def app_event(name):
    from base_plugin import AppEvent
    state.plugin.on_app_event(AppEvent[name])


@handler('account')
def account(accounts, active):
    state.accounts = accounts
    state.active = active


@handler('permissions')
def permissions(granted):
    state.granted = set(granted)


@handler('menu_click')
def menu_click(callback, context):
    from messages import make_context
    yoru.run_callback(callback, make_context(context))


@handler('settings')
def settings(callback=0):
    from ui.settings import serialize
    items = yoru.run_callback(callback) if callback else state.plugin.create_settings()
    return serialize(items or [])


@handler('setting_changed')
def setting_changed(key, value, callback=0):
    state.settings[key] = value
    if callback:
        yoru.run_callback(callback, value)


@handler('callback')
def callback(callback, args=()):
    yoru.run_callback(callback, *args)


@handler('dialog')
def dialog(number, event, value=0):
    from ui.alert import dialog_event
    dialog_event(number, event, value)


@handler('response')
def response(callback, method, data=None, error=None):
    import tl
    yoru.run_callback(callback, tl.decode_result(method, data) if data else None, tl.Error(error) if error else None)


@handler('ping')
def ping():
    return True

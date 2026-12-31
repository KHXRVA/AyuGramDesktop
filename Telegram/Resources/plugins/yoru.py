import heapq
import itertools
import sys
import threading
import time
import traceback

import core


class PluginPermissionError(PermissionError):
    pass


class NotOnDesktop(NotImplementedError):
    pass


class State:
    plugin = None
    plugin_id = ''
    data_dir = ''
    accounts = []
    active = 0
    language = 'en'
    version = ''
    settings = {}
    granted = set()


state = State()
stop_event = threading.Event()
_ids = itertools.count(1)
_waiting = {}
_callbacks = {}
_callback_ids = itertools.count(1)
_handlers = {}
_tasks = []
_tasks_ready = threading.Condition()
_order = itertools.count()
_pool = None


def _write(data):
    data['p'] = __context__.id
    core.write(data)


def post(method, **args):
    _write({'t': 'cmd', 'm': method, 'a': args})


def ask(method, timeout=30, **args):
    number = next(_ids)
    slot = [threading.Event(), None, None]
    _waiting[number] = slot
    _write({'t': 'ask', 'id': number, 'm': method, 'a': args})
    if threading.current_thread() is _ui_thread:
        timeout = min(timeout, 6)
    if not slot[0].wait(timeout):
        _waiting.pop(number, None)
        raise TimeoutError(method)
    if slot[2] == 'permission':
        raise PluginPermissionError('The user did not allow this plugin: ' + method)
    if slot[2]:
        raise RuntimeError(slot[2])
    return slot[1]


def log(text, level='info'):
    post('log', text=str(text)[:8000], level=level)


def log_exception(where=''):
    log((where + ': ' if where else '') + traceback.format_exc(), 'error')


def callback(function):
    if function is None:
        return 0
    number = next(_callback_ids)
    _callbacks[number] = function
    return number


def run_callback(number, *args):
    function = _callbacks.get(number)
    return call_flexible(function, *args) if function else None


def call_flexible(function, *args):
    import inspect
    try:
        signature = inspect.signature(function)
        limit = 0
        for item in signature.parameters.values():
            if item.kind == item.VAR_POSITIONAL:
                limit = len(args)
                break
            if item.kind in (item.POSITIONAL_ONLY, item.POSITIONAL_OR_KEYWORD):
                limit += 1
        args = args[:limit]
    except (TypeError, ValueError):
        pass
    return function(*args)


class Task:
    def __init__(self, function):
        self.function = function
        self.cancelled = False

    def cancel(self):
        self.cancelled = True

    def run(self):
        if self.cancelled:
            return
        try:
            self.function()
        except Exception:
            log_exception('Error in a scheduled call')


def run_ui(function, delay=0):
    task = Task(function)
    with _tasks_ready:
        heapq.heappush(_tasks, (time.monotonic() + max(delay or 0, 0) / 1000, next(_order), task))
        _tasks_ready.notify()
    return task


def run_background(function, delay=0):
    task = Task(function)

    def start():
        global _pool
        try:
            if _pool is None:
                from concurrent.futures import ThreadPoolExecutor
                _pool = ThreadPoolExecutor(max_workers=6)
            if not stop_event.is_set():
                _pool.submit(task.run)
        except RuntimeError:
            pass
    if delay:
        timer = threading.Timer(delay / 1000, start)
        timer.daemon = True
        timer.start()
    else:
        start()
    return task


def handler(name):
    def wrap(function):
        _handlers[name] = function
        return function
    return wrap


def _serve(message):
    number = message.get('id')
    try:
        result = _handlers[message['m']](**message.get('a', {}))
        if number:
            _write({'t': 'ret', 'id': number, 'r': result})
    except Exception:
        text = traceback.format_exc()
        log(text, 'error')
        if number:
            _write({'t': 'ret', 'id': number, 'e': text})


def receive(message):
    if message.get('t') == 'ret':
        slot = _waiting.pop(message.get('id'), None)
        if slot:
            slot[1] = message.get('r')
            slot[2] = message.get('e')
            slot[0].set()
    else:
        run_ui(lambda: _serve(message))


def finish():
    stop_event.set()
    run_ui(lambda: _handlers['unload']())
    run_ui(sys.exit)


def join(timeout):
    _ui_thread.join(timeout)
    if _pool is not None:
        _pool.shutdown(wait=False, cancel_futures=True)


def _loop():
    while True:
        with _tasks_ready:
            while True:
                now = time.monotonic()
                if _tasks and _tasks[0][0] <= now:
                    task = heapq.heappop(_tasks)[2]
                    break
                _tasks_ready.wait(_tasks[0][0] - now if _tasks else None)
        task.run()


_ui_thread = threading.Thread(target=_loop, name='ui-' + __context__.id, daemon=True)
_ui_thread.start()

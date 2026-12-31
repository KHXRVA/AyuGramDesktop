import os
import sys

_here = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [_here, os.path.join(os.path.dirname(_here), 'site')]

import threading
import time
import traceback

import core

core.start_output()
os.makedirs = core.makedirs
threading.excepthook = core.thread_failed


def answer(number, function):
    try:
        core.write({'t': 'ret', 'id': number, 'r': function()})
    except Exception:
        core.write({'t': 'ret', 'id': number, 'e': traceback.format_exc()})


def check(source):
    import plugin_check
    return plugin_check.check(source)


def control(message):
    number = message.get('id')
    args = message.get('a', {})
    if message.get('m') == 'check':
        answer(number, lambda: check(args['source']))
    elif message.get('m') == 'cpu':
        answer(number, lambda: int(time.process_time() * 1000))
    elif message.get('m') == 'drop':
        threading.Thread(target=answer, args=(number, lambda: core.drop(args['plugin'])), daemon=True).start()


threading.Thread.start = core.thread_start
core.write({'t': 'cmd', 'm': 'ready', 'a': {}})
core.read(control)

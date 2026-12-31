import yoru


def log(message, *args):
    yoru.log(message)


def run_on_ui_thread(func, delay=0):
    return yoru.run_ui(getattr(func, 'run', func), delay)


def copy_to_clipboard(text, *args, **kwargs):
    yoru.post('copy', text=str(text))
    return True


class _Listener:
    def __init__(self, fn=None, *args):
        self.fn = fn

    def __call__(self, *args):
        return yoru.call_flexible(self.fn, *args) if self.fn else None

    onClick = onLongClick = run = __call__


OnClickListener = OnLongClickListener = R = Runnable = _Listener

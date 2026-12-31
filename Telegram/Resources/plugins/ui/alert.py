import itertools

import yoru

_numbers = itertools.count(1)
_shown = {}


class AlertDialogBuilder:
    ALERT_TYPE_MESSAGE = 0
    ALERT_TYPE_LOADING = 2
    ALERT_TYPE_SPINNER = 3
    BUTTON_POSITIVE = -1
    BUTTON_NEGATIVE = -2
    BUTTON_NEUTRAL = -3

    def __init__(self, context=None, progress_style=0, resources_provider=None):
        self._context = context
        self._number = next(_numbers)
        self._data = {'title': '', 'message': '', 'items': [], 'buttons': {}, 'red': [], 'style': int(progress_style or 0), 'cancelable': True}
        self._listeners = {}
        self._items_listener = None
        self._view = None
        self._on_dismiss = None
        self._on_cancel = None

    def get_context(self):
        return self._context

    def set_title(self, title):
        self._data['title'] = str(title or '')
        self._refresh()
        return self

    def set_message(self, message):
        self._data['message'] = str(message or '')
        self._refresh()
        return self

    def set_view(self, view, height=-2):
        self._view = view
        fields = getattr(view, 'dialog_fields', None)
        if fields is None:
            raise yoru.NotOnDesktop('AlertDialogBuilder.set_view with ' + type(view).__name__)
        self._data['fields'] = fields()
        return self

    def set_items(self, items, listener=None, icons=None):
        self._data['items'] = [str(item) for item in items]
        self._items_listener = listener
        return self

    def _button(self, number, text, listener):
        self._data['buttons'][str(number)] = str(text)
        self._listeners[number] = listener
        return self

    def set_positive_button(self, text, listener=None):
        return self._button(self.BUTTON_POSITIVE, text, listener)

    def set_negative_button(self, text, listener=None):
        return self._button(self.BUTTON_NEGATIVE, text, listener)

    def set_neutral_button(self, text, listener=None):
        return self._button(self.BUTTON_NEUTRAL, text, listener)

    def make_button_red(self, button_type):
        self._data['red'].append(int(button_type))
        return self

    def set_on_dismiss_listener(self, listener=None):
        self._on_dismiss = listener
        return self

    def set_on_cancel_listener(self, listener=None):
        self._on_cancel = listener
        return self

    def set_cancelable(self, cancelable):
        self._data['cancelable'] = bool(cancelable)
        return self

    def set_canceled_on_touch_outside(self, cancel):
        return self

    def set_progress(self, progress):
        self._data['progress'] = int(progress)
        self._refresh()
        return self

    def _refresh(self):
        if self._number in _shown:
            yoru.post('dialog_update', number=self._number, data=self._data)

    def create(self):
        return self

    def show(self):
        _shown[self._number] = self
        yoru.post('dialog', number=self._number, data=self._data)
        return self

    def dismiss(self):
        if _shown.pop(self._number, None):
            yoru.post('dialog_close', number=self._number)
            if self._on_dismiss:
                yoru.call_flexible(self._on_dismiss, self)

    def get_dialog(self):
        return self if self._number in _shown else None

    def get_button(self, button_type):
        return None

    def __getattr__(self, name):
        if name.startswith('set_'):
            return lambda *args, **kwargs: self
        raise AttributeError(name)


def dialog_event(number, event, value=0):
    builder = _shown.get(number)
    if not builder:
        return
    if event == 'text':
        if hasattr(builder._view, 'dialog_text'):
            builder._view.dialog_text(value)
        return
    if event == 'closed':
        _shown.pop(number, None)
        for listener in (builder._on_cancel, builder._on_dismiss):
            if listener:
                yoru.call_flexible(listener, builder)
        return
    listener = builder._items_listener if event == 'item' else builder._listeners.get(value)
    if listener:
        yoru.call_flexible(listener, builder, value)
    builder.dismiss()

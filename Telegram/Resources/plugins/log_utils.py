import logging

import yoru


class _Handler(logging.Handler):
    def emit(self, record):
        try:
            text = self.format(record)
            level = 'error' if record.levelno >= logging.ERROR else 'warning' if record.levelno >= logging.WARNING else 'info'
            yoru.log(text, level)
        except Exception:
            self.handleError(record)


class PluginLogger(logging.Logger):
    def dump(self, value, *args, **kwargs):
        fields = getattr(value, '__dict__', None)
        self.info('%s %s', type(value).__name__, fields if fields is not None else repr(value))


_handler = _Handler()
_handler.setFormatter(logging.Formatter('%(message)s'))


def get_logger(name='plugin', *args, **kwargs):
    logger = logging.getLogger('yoru.%s.%s' % (yoru.state.plugin_id, name))
    if not isinstance(logger, PluginLogger):
        logger.__class__ = PluginLogger
    if _handler not in logger.handlers:
        logger.addHandler(_handler)
        logger.setLevel(logging.DEBUG)
        logger.propagate = False
    return logger

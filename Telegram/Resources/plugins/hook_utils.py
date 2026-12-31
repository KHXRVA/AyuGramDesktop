import java_bridge


def find_class(name):
    return java_bridge.known(name)


def get_private_field(obj, name):
    return getattr(obj, name, None)


def set_private_field(obj, name, value):
    setattr(obj, name, value)
    return True


get_static_private_field = get_private_field
set_static_private_field = set_private_field

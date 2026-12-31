import os

import yoru


def _dir(name):
    path = os.path.join(yoru.state.data_dir, name) if name else yoru.state.data_dir
    os.makedirs(path, exist_ok=True)
    return path


def get_plugins_dir():
    return _dir('')


def get_cache_dir():
    return _dir('cache')


def get_files_dir():
    return _dir('files')


def get_images_dir():
    return _dir('images')


def get_videos_dir():
    return _dir('videos')


def get_audios_dir():
    return _dir('audios')


def get_documents_dir():
    return _dir('documents')


def ensure_dir_exists(path):
    os.makedirs(str(path), exist_ok=True)


def list_dir(path, recursive=False, include_files=True, include_dirs=False, extensions=None):
    result = []
    for root, folders, files in os.walk(str(path)):
        if include_dirs:
            result += [os.path.join(root, item) for item in folders]
        if include_files:
            result += [os.path.join(root, item) for item in files if not extensions or item.lower().endswith(tuple(extensions))]
        if not recursive:
            break
    return result


def _write(path, content, mode, **options):
    with open(str(path), mode, **options) as file:
        file.write(content)


def write_file(path, content):
    _write(path, str(content), 'w', encoding='utf-8')


def write_file_bytes(path, content):
    _write(path, bytes(content), 'wb')


def _read(path, mode, **options):
    try:
        with open(str(path), mode, **options) as file:
            return file.read()
    except OSError as error:
        yoru.log('read_file: %s' % error, 'warning')
        return None


def read_file(path):
    return _read(path, 'r', encoding='utf-8', errors='replace')


def read_file_bytes(path):
    return _read(path, 'rb')


def delete_file(path):
    try:
        os.remove(str(path))
        return True
    except OSError:
        return False

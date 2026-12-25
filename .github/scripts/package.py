import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import traceback
import zipfile

KEY_ID = "ayu-2026a"
WINDOWS = sys.platform == "win32"
FILES = (
    ("AyuGram.exe", "Updater.exe", "modules/x64/TelegramWidgetHelper.exe")
    if WINDOWS
    else ("AyuGram", "Updater", "TelegramHelpers/TelegramWidgetHelper")
)


def fail(text):
    text = text.strip()[-3500:]
    text = text.replace("%", "%25").replace("\r", "").replace("\n", "%0A")
    print("::error::" + text, flush=True)
    sys.exit(1)


def run(command, **kwargs):
    result = subprocess.run(
        command,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        **kwargs)
    output = result.stdout.decode("utf-8", "replace")
    print(output, flush=True)
    if result.returncode:
        fail("%s exited with code %d\n%s" % (
            os.path.basename(command[0]), result.returncode, output))


def read(root, *parts):
    with open(os.path.join(root, *parts), encoding="utf-8") as f:
        return f.read()


def version(root):
    text = read(root, "Telegram", "build", "version")
    number = re.search(r"^AppVersion\s+(\d+)", text, re.MULTILINE)[1]
    name = re.search(r"^AppVersionStr\s+(\S+)", text, re.MULTILINE)[1]
    options = read(root, "Telegram", "cmake", "telegram_options.cmake")
    revision = int(re.search(r"set\(AYU_BUILD_REVISION (\d+)\)", options)[1])
    return number, name, revision


def stage(source, target):
    for name in FILES:
        path = os.path.join(target, *name.split("/"))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        shutil.copy2(os.path.join(source, *name.split("/")), path)
        if not WINDOWS:
            if "/" not in name:
                run(["strip", path])
            os.chmod(path, 0o755)


def archive(folder, path):
    if WINDOWS:
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as f:
            for name in FILES:
                f.write(os.path.join(folder, *name.split("/")), name)
    else:
        with tarfile.open(path, "w:xz") as f:
            f.add(folder, "AyuGram")


def pack(root, source, folder, number, revision, destination, name):
    key = os.environ.get("UPDATE_SIGN_KEY", "").strip()
    if not key:
        print("::warning::UPDATE_SIGN_KEY is not set, the update package is skipped.")
        return
    packer = os.path.join(source, "Packer.exe" if WINDOWS else "Packer")
    handle, path = tempfile.mkstemp()
    try:
        with os.fdopen(handle, "w", newline="\n") as f:
            f.write(key.replace("\r", "") + "\n")
        command = [packer]
        for file in FILES:
            command += ["-path", file]
        command += [
            "-version", number,
            "-target", "win64" if WINDOWS else "linux",
            "-channel", "stable",
            "-counter", str(revision),
            "-keys-loc", os.path.join(root, "Telegram", "Resources", "update"),
            "-local-key", path,
            "-local-key-id", KEY_ID,
        ]
        run(command, cwd=folder)
    finally:
        os.remove(path)
    base = "td-update-%s-x64-%s" % ("win" if WINDOWS else "linux", number)
    if revision:
        base += "-r%d" % revision
    shutil.move(os.path.join(folder, base), os.path.join(destination, name))


def main():
    root, edition, destination = sys.argv[1:]
    root = os.path.abspath(root)
    destination = os.path.abspath(destination)
    number, text, revision = version(root)
    source = os.path.join(root, "out", "Release")
    suffix = ("-r%d" % revision if revision else "") + (
        "" if edition == "community" else "-regular")
    system = "windows" if WINDOWS else "linux"
    os.makedirs(destination, exist_ok=True)
    with tempfile.TemporaryDirectory() as temp:
        folder = os.path.join(temp, "AyuGram")
        stage(source, folder)
        archive(folder, os.path.join(
            destination,
            "AyuGram-%s%s-%s.%s" % (text, suffix, system, "zip" if WINDOWS else "tar.xz")))
        pack(root, source, folder, number, revision, destination,
             "td-update-%s-x64-%s%s" % ("win" if WINDOWS else "linux", number, suffix))
    for name in sorted(os.listdir(destination)):
        size = os.path.getsize(os.path.join(destination, name))
        print("%s %d" % (name, size))


try:
    main()
except Exception:
    fail(traceback.format_exc())

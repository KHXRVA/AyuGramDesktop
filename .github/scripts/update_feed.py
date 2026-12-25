import json
import os
import re
import sys

NAME = re.compile(r"^td-update-(win|linux)-x64-(\d+)(?:-r(\d+))?(-regular)?$")
PLATFORMS = {"win": "win64", "linux": "linux"}


def main():
    folder, base = sys.argv[1:]
    feeds = {"update.json": {}, "update-regular.json": {}}
    for name in sorted(os.listdir(folder)):
        match = NAME.match(name)
        if not match:
            continue
        system, version, revision, regular = match.groups()
        feed = feeds["update-regular.json" if regular else "update.json"]
        feed[PLATFORMS[system]] = {
            "stable": {
                "released": version,
                "revision": int(revision or 0),
                "link": base.rstrip("/") + "/" + name,
            },
        }
    for name, feed in feeds.items():
        if len(feed) != len(PLATFORMS):
            sys.exit("%s does not cover every platform: %s" % (name, sorted(feed)))
        with open(os.path.join(folder, name), "w", encoding="utf-8", newline="\n") as f:
            json.dump(feed, f, indent=2)
        print(name, json.dumps(feed))


main()

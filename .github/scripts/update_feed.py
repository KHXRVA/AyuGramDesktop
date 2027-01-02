import json
import os
import re
import sys

NAME = re.compile(r"^td-update-(win|linux)-x64-(\d+)(?:-r(\d+))?$")
PLATFORMS = {"win": "win64", "linux": "linux"}


def main():
    folder, base = sys.argv[1:]
    feed = {}
    for name in sorted(os.listdir(folder)):
        match = NAME.match(name)
        if not match:
            continue
        system, version, revision = match.groups()
        feed[PLATFORMS[system]] = {
            "stable": {
                "released": version,
                "revision": int(revision or 0),
                "link": base.rstrip("/") + "/" + name,
            },
        }
    if len(feed) != len(PLATFORMS):
        sys.exit("The feed does not cover every platform: %s" % sorted(feed))
    with open(os.path.join(folder, "update.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(feed, f, indent=2)
    print(json.dumps(feed))


main()

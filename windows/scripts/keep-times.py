#!/usr/bin/env python3
"""For the server build: a fresh checkout gives every file a new date, and everything would be built again.
Files whose contents are those of the last build get the date they had then. `keep-times.py <build folder>`, before building."""
import hashlib, json, os, sys, time
build, now = sys.argv[1], time.time()
book = os.path.join(build, "times.json")
try: old = json.load(open(book))
except (OSError, ValueError): old = {}
new, kept = {}, 0
for top in ("CMakeLists.txt", "src", "packaging", "tests", "cmake"):
    for folder, _, files in os.walk(top) if os.path.isdir(top) else [(".", [], [top])]:
        for name in files:
            path = os.path.join(folder, name)
            digest = hashlib.sha256(open(path, "rb").read()).hexdigest()
            before = old.get(path)
            same = before and before[0] == digest
            when = before[1] if same else now
            os.utime(path, (when, when))
            new[path] = [digest, when]
            kept += bool(same)
gone = set(old) - set(new)
os.makedirs(build, exist_ok=True)
json.dump(new, open(book, "w"))
print(f"{kept} files as before, {len(new) - kept} new or changed, {len(gone)} gone")

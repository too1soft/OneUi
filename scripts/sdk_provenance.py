"""Hash the same source input closure on every native SDK build host."""
import hashlib
import json
from sdk_distribution import digest


def source_identity(source):
    entries = []
    for folder in ("include", "src", "cmake"):
        for path in sorted((source / folder).rglob("*")):
            if path.is_symlink():
                raise ValueError("Linked source input: " + str(path))
            if path.is_file():
                entries.append(dict(path=path.relative_to(source).as_posix(),
                                    size=path.stat().st_size, sha256=digest(path)))
    for name in ("CMakeLists.txt", "scripts/embed-compressed-binary.py", "scripts/prepare-icu-data.py"):
        path = source / name
        entries.append(dict(path=name, size=path.stat().st_size, sha256=digest(path)))
    entries.sort(key=lambda item: item["path"])
    encoded = json.dumps(entries, sort_keys=True, separators=(",", ":")).encode()
    return entries, hashlib.sha256(encoded).hexdigest()

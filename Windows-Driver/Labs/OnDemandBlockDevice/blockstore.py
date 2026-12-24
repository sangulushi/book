"""Read-only, versioned block store for synthetic image files (Python 3.8+)."""
import argparse
import hashlib
import json
import os

BLOCK = 32 * 1024
MAX_READ = 1024 * 1024


def digest(data):
    return hashlib.sha256(data).hexdigest()


def canonical(manifest):
    return json.dumps(manifest, sort_keys=True, separators=(",", ":")).encode()


def make_manifest(path):
    size = os.path.getsize(path)
    hashes = []
    with open(path, "rb") as f:
        while True:
            data = f.read(BLOCK)
            if not data:
                break
            hashes.append(digest(data))
        if f.tell() != size:
            raise ValueError("source changed during manifest creation")
    return {"version": 1, "size": size, "block_size": BLOCK, "sha256": hashes}


def load_manifest(path):
    with open(path, "r", encoding="utf-8") as f:
        m = json.load(f)
    if (m["version"] != 1 or m["block_size"] != BLOCK
            or type(m["size"]) is not int or m["size"] < 0
            or len(m["sha256"]) != (m["size"] + BLOCK - 1) // BLOCK):
        raise ValueError("invalid manifest")
    for h in m["sha256"]:
        if not isinstance(h, str) or len(h) != 64 or any(
                c not in "0123456789abcdef" for c in h):
            raise ValueError("invalid hash")
    return m


def check_index(m, index):
    if type(index) is not int or not 0 <= index < len(m["sha256"]):
        raise ValueError("bad block index")
    return min(BLOCK, m["size"] - index * BLOCK)


def verify(m, index, data):
    n = check_index(m, index)
    if len(data) != n or digest(data) != m["sha256"][index]:
        raise IOError("block length/hash mismatch")
    return data


def local_block(path, m, index):
    n = check_index(m, index)
    with open(path, "rb") as f:
        f.seek(index * BLOCK)
        return verify(m, index, f.read(n))


def read_range(m, offset, length, fetch):
    if (type(offset) is not int or type(length) is not int
            or not 0 <= offset <= m["size"] or not 0 <= length <= MAX_READ
            or length > m["size"] - offset):
        raise ValueError("bad read range")
    result = bytearray()
    while length:
        index, in_block = divmod(offset, BLOCK)
        data = verify(m, index, fetch(index))
        take = min(length, len(data) - in_block)
        result.extend(data[in_block:in_block + take])
        offset += take
        length -= take
    return bytes(result)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("image")
    p.add_argument("manifest")
    args = p.parse_args()
    m = make_manifest(args.image)
    # Exclusive create avoids replacing an existing trusted manifest.
    with open(args.manifest, "x", encoding="utf-8") as f:
        json.dump(m, f, indent=2)
    print("image_id", digest(canonical(m)), "blocks", len(m["sha256"]))


if __name__ == "__main__":
    main()

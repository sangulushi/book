"""Tests with synthetic image bytes only; optional live loopback server test."""
import argparse
import concurrent.futures
import os
import random
import tempfile
import threading
import time
from blockstore import BLOCK, make_manifest, local_block, read_range
from on_demand import BlockCache
from remote_blocks import remote_block

def main(live):
    rng = random.Random(42)
    original = bytes(rng.randrange(256) for _ in range(BLOCK * 3 + 19))
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "synthetic.img")
        with open(path, "wb") as f:
            f.write(original)
        m = make_manifest(path)
        fetch = lambda manifest, idx, deadline: local_block(path, manifest, idx)
        for off, length in [(0, 0), (BLOCK - 8, 20),
                            (BLOCK * 3, 19), (0, len(original))]:
            assert read_range(m, off, length,
                              lambda idx: local_block(path, m, idx)) == original[off:off+length]
        for off, n in [(-1, 1), (len(original), 1)]:
            try:
                read_range(m, off, n, lambda idx: local_block(path, m, idx))
            except ValueError:
                pass
            else:
                raise AssertionError("bad range accepted")
        for _ in range(100):
            off = rng.randrange(len(original))
            n = min(rng.randrange(1024), len(original)-off)
            assert read_range(m,off,n,
                        lambda idx:local_block(path,m,idx)) == original[off:off+n]
        gate = threading.Barrier(4)
        def delayed(manifest, idx, deadline):
            time.sleep(.1)
            return fetch(manifest, idx, deadline)
        c = BlockCache(m, delayed)
        def reader():
            gate.wait(timeout=3)
            return c.read(0, 32)
        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
            values = list(pool.map(lambda _: reader(), range(4)))
        assert all(v == original[:32] for v in values)
        assert c.downloads == 1
        assert c.read(0, 32) == original[:32] and c.hits >= 1
        corrupt = BlockCache(m, lambda mm,i,d: bytes(BLOCK))
        try:
            corrupt.read(0,1)
        except IOError:
            assert not corrupt.cache
        else:
            raise AssertionError("corrupt block accepted")
        print("PASS: range, random reads, dedup, cache hit, corrupt block")
        if live:
            print("Live mode expects a server holding this exact synthetic manifest.")
            assert remote_block(m,0) == original[:BLOCK]
            print("PASS: loopback block")
if __name__ == "__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--live",action="store_true")
    main(p.parse_args().live)

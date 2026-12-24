"""Bounded, in-memory read-only block cache with in-flight deduplication."""
from collections import OrderedDict
from concurrent.futures import Future
from threading import Lock
import time
from blockstore import read_range, verify
from remote_blocks import remote_block, remaining


class BlockCache:
    def __init__(self, manifest, fetch=remote_block, capacity=16, max_pending=8):
        if capacity <= 0 or max_pending <= 0:
            raise ValueError("positive limits required")
        self.manifest, self.fetch = manifest, fetch
        self.capacity, self.max_pending = capacity, max_pending
        self.cache, self.pending = OrderedDict(), {}
        self.lock = Lock()
        self.hits = self.downloads = self.joined = 0

    def block(self, idx, deadline):
        remaining(deadline)
        with self.lock:
            if idx in self.cache:
                self.hits += 1
                self.cache.move_to_end(idx)
                return self.cache[idx]
            future = self.pending.get(idx)
            owner = future is None
            if owner:
                if len(self.pending) >= self.max_pending:
                    raise IOError("too many pending blocks")
                future = Future()
                self.pending[idx] = future
                self.downloads += 1
            else:
                self.joined += 1
        if not owner:
            # A timed-out waiter must not cancel a shared download.
            return future.result(timeout=remaining(deadline))
        try:
            data = verify(self.manifest, idx,
                          self.fetch(self.manifest, idx, deadline))
            remaining(deadline)
            with self.lock:
                self.cache[idx] = data
                self.cache.move_to_end(idx)
                while len(self.cache) > self.capacity:
                    self.cache.popitem(last=False)
                del self.pending[idx]
            future.set_result(data)
            return data
        except Exception as exc:
            with self.lock:
                self.pending.pop(idx, None)
            future.set_exception(exc)
            raise

    def read(self, offset, length, timeout=3):
        deadline = time.monotonic() + timeout
        result = read_range(self.manifest, offset, length,
                            lambda idx: self.block(idx, deadline))
        remaining(deadline)
        return result

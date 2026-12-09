# Mini Storage Engine (Bitcask-Inspired KV Store)

A lightweight, append-only key-value storage engine written in portable C++17, inspired by the [Bitcask](https://riak.com/assets/bitcask-intro.pdf) storage model.

## Architecture

1. **Append-Only Write-Ahead Log (`data.txt`)**
   - Every `put()` and `remove()` appends a record sequentially to `data.txt` and flushes it to disk (`std::ios::app | std::ios::binary`).
   - Sequential appends avoid random write amplification.

2. **Length-Prefixed Record Framing**
   - Records use explicit byte lengths instead of delimiter-based parsing so keys and values can safely contain spaces and newlines (`\n`):
     - `PUT <key_len> <val_len>\n<key><val>\n`
     - `DEL <key_len>\n<key>\n`

3. **In-Memory Byte-Offset Index (`keydir`)**
   - `keydir` is a `std::unordered_map<std::string, ValueLoc>` mapping each live key to its exact `{offset, size}` in `data.txt`.
   - On `put()`, `tellp()` captures the byte offset where the value begins.
   - On `get()`, `seekg(offset)` jumps directly to the value on disk and reads `size` bytes—no full-file scan needed.

4. **Crash-Tail Recovery (`recover()`)**
   - On startup, `KVStore` removes any leftover `data.txt.compact` file from an interrupted compaction and scans `data.txt` once to rebuild `keydir`.
   - If a crash leaves an incomplete/truncated record at the tail of `data.txt`, `recover()` detects the short read via `gcount()` / stream state and safely stops, preserving all prior committed records.

5. **Atomic Log Compaction (`compact()`)**
   - Repeated overwrites and deletes leave stale records on disk.
   - `compact()` rewrites only the live keys from `keydir` into a temporary file (`data.txt.compact`), flushes and closes it, closes `log_file`, atomically swaps it into place with `std::filesystem::rename("data.txt.compact", "data.txt")`, updates `keydir`, and reopens `log_file`.

## Complexity

| Operation | Time Complexity | Disk I/O |
| :--- | :--- | :--- |
| `put(key, val)` | $O(1)$ average (plus payload size) | 1 sequential append |
| `remove(key)` | $O(1)$ average | 1 sequential tombstone append |
| `get(key)` | $O(1)$ average | 1 random seek (`seekg`) + read |
| `recover()` | $O(N)$ log records on startup | 1 sequential log scan |
| `compact()` | $O(K)$ live keys | Read live values + write compact file + atomic rename |

## Trade-Offs

- **RAM Limit for Keys:** All live keys and their `ValueLoc` metadata must fit in memory (`keydir`). Values stay on disk and are fetched on demand.
- **No Sorted Range Scans:** Because `keydir` uses a hash table (`std::unordered_map`), point lookups are $O(1)$, but ordered iteration and range queries (`scan(start, end)`) are not supported (unlike LSM-trees or B-trees).
- **Single-Process File Ownership:** Designed as an embedded single-writer store without multi-process file locking or concurrent reader/writer synchronization.

## Build & Run Tests

Compile and run the test suite with any C++17 compiler:

```bash
g++ -std=c++17 -O2 tests.cpp -o tests && ./tests
```

On Windows PowerShell:

```powershell
g++ -std=c++17 -O2 tests.cpp -o tests.exe; if ($?) { .\tests.exe }
```

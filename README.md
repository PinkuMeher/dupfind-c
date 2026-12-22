# 🔍 dupfind — find duplicate files, safely

Downloads folder full of `photo (1).jpg`, `photo (2).jpg`, and three
copies of the same PDF? **dupfind** scans a directory tree and shows you
exactly which files are identical copies — and how much space the extras
take.

It **never deletes anything**. It only reports, so you stay in control.

Written in dependency-free C, because scanning thousands of files should
be instant.

## How it works

1. Walk the directory tree (skipping symlinks and `.git` folders)
2. Group files by size — different size means definitely not duplicates
3. Hash only the same-sized candidates with FNV-1a (64-bit)
4. Report groups with identical size *and* hash, largest first

That size-first trick means most files are never even opened, so scans
stay fast on big folders.

## Build

```sh
make
```

Or directly:

```sh
cc -std=c11 -Wall -Wextra -O2 -o dupfind main.c
```

## Usage

```sh
./dupfind ~/Downloads
```

```text
Duplicate group (3 copies, 2.4 MB each):
  /home/you/Downloads/photo.jpg
  /home/you/Downloads/photo (1).jpg
  /home/you/Downloads/backup/photo.jpg

Scanned 128 files in /home/you/Downloads. Found 1 duplicate group; extra copies take 4.8 MB.
Nothing was deleted - review the groups above and remove copies yourself.
```

Only care about big files?

```sh
./dupfind . --min-size 1MB
```

Sizes accept `B`, `KB`, `MB`, and `GB` suffixes (for example `500KB`).

## Tests

```sh
make test
```

Builds the tool and checks it against a temporary folder with known
duplicates, nested folders, same-size-but-different files, and the
`--min-size` filter.

## What I learned building this

- Recursive directory traversal with `opendir` / `readdir` and `lstat`
- Why you should *not* follow symlinks blindly when scanning a disk
- Hashing files in chunks instead of loading them into memory
- Sorting with `qsort` to turn grouping into a simple linear scan
- Designing a tool that's safe by default: report first, delete never

## A note on hashes

FNV-1a is fast, not cryptographic. Two different files *could* in theory
collide, so glance at a group before deleting anything precious. For
everyday duplicate hunting, size + 64-bit hash is more than enough.

## Roadmap

- [ ] `--json` output for scripting
- [ ] Compare against a reference folder ("which of these already exist in my backup?")
- [ ] Progress indicator for very large scans

## License

MIT — see [LICENSE](LICENSE).

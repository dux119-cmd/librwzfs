# rwzfs

A C++ library that lets a program read an archive as if it were a folder, and write to it through a
private overlay, using the same calls it already makes for ordinary files. The archive is a
[DwarFS](https://github.com/mhx/dwarfs) image: compressed, deduplicated, and read-only. It suits emulators and
preservation tools, where a game collection is large, read far more often than it changes, and must not be
silently modified.

## How it works

Mounting an archive gives it a virtual directory named after the archive: `C:\Games\MyGame.dwarfs` appears as
`C:\Games\MyGame`. Paths under that directory are the archive's content, with any changes in an overlay directory
on top. Relative paths resolve inside the archive while it is the working directory. Every other path goes to the
host filesystem unchanged, and a program that never mounts an archive behaves exactly as it did before.

- **Read.** Reads fetch only the blocks they need, through DwarFS's block cache. A small read-ahead worker
  (two decompression threads, 32 KiB read-ahead) fetches the next blocks while the program works on the current one.
- **Write.** Every write goes to the overlay. A write shadows the archive copy, and deleting a file writes a
  whiteout. The archive is never touched.
- **Revise.** Writes the merged view (archive plus overlay) to a new archive, such as `game-rev1.dwarfs`, and
  clears the overlay. Use it when a patch or save state should become part of the collection.

## Benefits

- **Many releases, stored once.** Regions, revisions, hacks and betas of the same game share most of their bytes.
  DwarFS deduplicates across the whole archive, so each shared block is stored once. Measure your own collection:
  the saving depends on the content.
- **Random access.** A game does not have to be unpacked to be played.
- **Preserved archives stay preserved.** Nothing in the archive changes until you revise it.
- **One API for host and archive files.** The wrappers keep the names and error behaviour of the calls they
  replace, so existing code can switch with a search and replace, or with the included vendoring tool.
- **Host files still work.** Without an archive, or for paths outside the root, every call behaves as the
  platform's own.

## Usage

    #include "rwzfs/rwz.h"

    // The archive appears as C:\Games\MyGame (its name without the extension) while the session lives.
    auto game = rwz::session::open("C:\\Games\\MyGame.dwarfs");
    if (!game) return 1;

    // Absolute paths:
    std::FILE* rom = rwz::stdio::fopen("C:\\Games\\MyGame\\Game.nes", "rb");
    rwz::stdio::fclose(rom);

    // Relative paths, with the archive as the working directory:
    rom = rwz::stdio::fopen("Game.nes", "rb");
    rwz::stdio::fclose(rom);

    // Unmounts when `game` goes out of scope.

`rwz::revise_archive` and `rwz::create_archive` write new archives. `examples/usage.cpp` is a complete program,
and `rwz-tool` (`open`, `revise`, `create`) is the command-line front end. See `docs/USAGE.md`.

## Replacement calls

Each wrapper has the name of the call it replaces, in its namespace. Header: `rwzfs/rwz.h` includes them all.

| Namespace | Replaces | Wrappers |
|---|---|---|
| `rwz::posix` | POSIX | `open` `close` `read` `write` `lseek` `stat` `fstat` `access` `chmod` `chdir` `getcwd` `realpath` `mkdir` `rmdir` `unlink` `truncate` `ftruncate` `fsync` `futimens` `utimensat` `opendir` `readdir` `closedir` `dup` `fcntl` `ioctl` `mmap` `glob` `globfree` `getxattr` `setxattr` `fsetxattr` |
| `rwz::posix` | `stat` (all platforms) | `stat` (in `rwzfs/io/stat.h`) |
| `rwz::stdio` | C stdio | `fopen` `fclose` `fread` `fwrite` `fseek` `fseeko` `ftell` `ftello` `fflush` `remove` `rename` `fileno` `fdopen` `dup` `fopen_s` `wfopen` `wfopen_s` |
| `rwz::stdio` | C++ streams | `file_istream` `file_ostream` (`std::istream` and `std::ostream` over the wrappers) |
| `rwz::win32` | Win32 files | `create_file` (`CreateFileW`) `read_file` `write_file` `close_handle` `set_file_pointer` `set_end_of_file` `get_file_time` `set_file_time` `get_file_attributes` `set_file_attributes` `delete_file` `remove_directory` `create_directory` `move_file` `move_file_ex` `path_file_exists` `get_temp_file_name` |
| `rwz::win32` | Win32 find and CRT listing | `find_first_file` `find_next_file` `find_close` (`FindFirstFileW` and friends) `wfindfirst` `wfindnext` `findclose` (`_wfindfirst` and friends) `wfindfirsti64` `wfindnexti64` |
| `rwz::fs` | `std::filesystem` | `exists` `status` `is_directory` `is_regular_file` `is_symlink` `file_size` `last_write_time` `permissions` `resize_file` `space` `copy` `create_directory` `create_directories` `remove` `remove_all` `rename` `read_symlink` `current_path` `canonical` `absolute` `proximate` `equivalent` `directory_iterator` `recursive_directory_iterator` |

Each `rwz::fs` function has an `std::error_code` form and a throwing form, as `std::filesystem` does.

The vendoring tool (`tools/rwzfs_vendor.py`) rewrites a CMake C++ project's calls to these names, one commit per
change, and leaves for review any call that might be the project's own function. C sources are rewritten to the
C interface, `rwzfs/rwz_c.h` (`rwz_stdio_*`, `rwz_posix_*`).

## Platforms

| | Linux | macOS | Windows |
|---|---|---|---|
| Archive read and overlay writes | yes | yes | yes |
| C stdio on archive files | callback stream, no copy | callback stream, no copy | read-only temporary copy, removed on `fclose` |
| Create and revise archives | yes | yes | yes |

Windows has no callback-based `FILE*`, so C stdio reads of an archive file copy the file to a temporary file.
`CreateFileW` and `ReadFile` read in chunks, with no copy.

## Limits

- **Read-only archives.** Changes go to the overlay. Editing an archive means revising it.
- **Times.** Modification times are stored to the second. Access times are not stored.
- **Ownership.** Not stored. As with a zip file, whoever mounts the archive owns its contents.
- **Symlinks.** Symlinks in the archive are followed. Symlinks cannot be created or renamed in the overlay.
- **Revision copies the view.** It flattens the merged view into a scratch directory beside the new archive first,
  so it needs free space for one uncompressed copy of the tree.
- **Standard streams built from a path** (for example `std::ifstream`) bypass the wrappers. The vendoring tool
  replaces the common forms.

## Building

Requirements: CMake 3.21 or newer, and a C++ compiler. Programs that use the headers need C++20. Building with
archive support (the default) needs C++23, because dwarfs's headers use `std::byteswap`. Without it
(`RWZFS_WITH_DWARFS=OFF`) the library needs only C++20. For the managed dependencies, also bash, git and curl.

    cmake -S . -B build                             # managed dependencies (vcpkg by default), built once
    cmake --build build --parallel
    ctest --test-dir build --output-on-failure

`RWZFS_DEPS` chooses where dwarfs and its libraries come from:

| Value | Meaning |
|---|---|
| `vcpkg` (default) | vcpkg installs the libraries from `vcpkg.json`. Found through `VCPKG_ROOT`. |
| `scripts` | `scripts/deps` builds them from pinned, checksummed sources into `build-deps/`. No vcpkg needed. |
| `system` | Uses installed libraries, with dwarfs at `DWARFS_PREFIX`. |

Other options: `RWZFS_WITH_DWARFS` (archive support, default on), `RWZFS_BUILD_TESTS` and `RWZFS_BUILD_EXAMPLES`
(on for a standalone build), and `RWZFS_SANITIZE` (AddressSanitizer and UBSan). Without dwarfs, the POSIX and
Windows wrappers still build: `cmake -S . -B build -DRWZFS_WITH_DWARFS=OFF`.

## Documentation

- `docs/USAGE.md`: the API, with examples
- `docs/archive_creation.md`: creating and revising archives
- `docs/archive_access.md`, `docs/overlay_design.md`, `docs/cwd_design.md`: how paths and writes behave
- `docs/VENDORING.md`: the vendoring tool
- `docs/STATIC_BUILD.md`: the managed dependencies
- `docs/WINDOWS_STDIO_PLAN.md`: C stdio on Windows
- `docs/HANDOVER.md`: status and open items

## License

No license file has been added to this tree yet. Add one before distributing the library.

# Archive creation and revision

Creation and revision both write archives through `dwarfs_mkdwarfs`: the mkdwarfs entry point, the same code the
`mkdwarfs` command runs, packaged as a library. rwzfs passes it arguments; it does not reimplement the writer. A
revision first flattens the merged view into a scratch directory beside the new archive (see below).

## create_archive

`rwz::create_archive(source_dir, output, options)` archives a host directory. It runs mkdwarfs with:

- `-l9`: the level-9 preset, the defaults for everything not set below.
- `-S<bits>` and `-B<lookback>`, `--compression=<compressor>`: from the size tier (see Size tiers), unless the caller
  set its own value.
- `-W<size> -w<step>`: the segmenter window from the size tier (see the table).
- `--bloom-filter-size=10 --pack-metadata=all --file-hash=xxh3-64 --set-owner=0 --set-group=0`, and
  `--no-hardlink-table --no-section-index --no-sparse-files`.
- `--no-history` and `--no-create-timestamp`.
- `--categorize`, when the source has `.wav` files. mkdwarfs then uses its default categorizers, and the PCM
  settings below apply.
- `--set-time=<seconds>`, when `options.timestamp` is set.

### Size tiers

The compression, block size and lookback come from the size of the source tree, unless the caller set its own value.
The tiers are `kSizeTiers` in `include/rwzfs/archive/create.h`:

| Tier   | Source size       | Compression           | Block size | Lookback blocks | Window (size / step) |
|--------|-------------------|-----------------------|------------|-----------------|----------------------|
| Tiny   | up to 64 MiB      | `lzma:level=9:mf=bt4` | 16 MiB     | 1               | 12 / 1               |
| Small  | up to 256 MiB     | `zstd:level=22`       | 8 MiB      | 2               | 6 / 2                |
| Medium | up to 384 MiB     | `zstd:level=22`       | 4 MiB      | 8               | 6 / 2                |
| Large  | more than 384 MiB | `zstd:level=22`       | 2 MiB      | 12              | 6 / 2                |

- **Caller settings**: `options.compression`, `options.block_size_bits` and `options.max_lookback_blocks`. Leaving a
  setting at its default (`kDefaultCompression`, `kDefaultBlockSizeBits`, and 0 for the lookback) lets the tier decide.

### PCM audio

When the source has `.wav` files, mkdwarfs's own `-l9` defaults for PCM apply: a waveform window of 16 and FLAC level
8. rwzfs sets nothing for PCM.

### Output and errors

mkdwarfs writes `<output>` directly. A failed run removes it. `create_archive` refuses an output that already exists
(`already_exists`) and a source that is not a directory (`source_missing`).

Error values: `source_missing`, `already_exists`, and `tool_failed` (mkdwarfs returned a non-zero status, for example
for an unknown compression option; its messages go to `options.log`, and the exit code is logged), `io`,
`unsupported_platform` (a build without dwarfs).

### Progress

mkdwarfs prints its own progress as plain lines (`--progress=simple`, no redrawn bars), to `options.log`, or to
standard error when no log is given. mkdwarfs gets a plain terminal (no colours or cursor movement) and a fresh stream
over the same buffer, so the caller's stream formatting and error state do not reach it. `options.on_progress` is separate: mkdwarfs reports nothing that rwzfs can read, so it is called
once, after a successful run, with `final` set and `bytes_written` set to the archive's size. There are no intermediate
calls.

## create_archive_from_view

`rwz::create_archive_from_view(mountpoint, output, options)` is the earlier writer, which reads the merged view
directly through the library's own calls. Revisions no longer use it; it remains for callers that want a view archive
without a scratch tree.

## revise_archive

`rwz::revise_archive(mountpoint, options)` revises the archive mounted at `mountpoint`:

1. Requires an archive mounted at exactly `mountpoint` with a non-empty overlay. Otherwise `no_changes` or
   `mount_not_found`.
2. Flattens the merged view (overlay wins, whiteouts applied) into `<revision>.scratch` beside the archive. Otherwise
   `flatten_failed`.
3. Creates `<stem>-revN<ext>` from the scratch directory with `create_archive`, using the tier chosen for the flattened
   size. Otherwise `create_failed`. The scratch directory is removed whatever the outcome.
4. Unmounts and clears the old overlay's `data/`, `whiteouts/` and `opaque/`.
5. Returns the new archive path. The caller mounts it to continue.

Naming: the stem is the archive file name up to its first dot, as in the overlay rule.
- `archive.dwarfs` → `archive-rev1.dwarfs`
- `archive-rev1.dwarfs` → `archive-rev2.dwarfs`
- `archive-revx.dwarfs` → `archive-revx-rev1.dwarfs` (only a numeric suffix counts)

## Decisions

- Revision unmounts the old archive. The old overlay is cleared only after the new archive exists, so a failed revision
  keeps all changes.
- Clearing the old overlay is best effort after the new archive exists. A failure there does not undo the revision.
- A revision copies the merged view once into the scratch directory, then mkdwarfs reads that copy. It needs free space
  for one uncompressed copy of the tree beside the archive. Streaming the view directly to mkdwarfs would avoid the
  copy; that needs a file-view implementation over the mounted view and is not done.
- The archive's owners are zero (no owners are stored).

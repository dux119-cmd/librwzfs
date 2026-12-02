#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>

namespace rwz {

// Compression used when the caller does not choose one. wlog and strat need a
// zstd build that exposes those parameters (the dwarfs-bundled zstd does). The
// dwarfs level-7 profile (mkdwarfs -l 7): zstd:level=21 for data (the
// per-category overrides below apply to pcmaudio and fits), zstd:level=16 for
// the schema, zstd:level=22 for metadata, window size 12, window step 3, and
// nilsimsa inode ordering. The overrides are the block size, 512 KiB (level 7
// uses 16 MiB, 2^24), and the image level (zstd:level=21 for fits, where level
// 7 uses level 16).
inline constexpr const char* kDefaultCompression = "zstd:level=21";
inline constexpr unsigned kDefaultBlockSizeBits  = 19;

// A directory under kSmallArchiveBytes is archived with mkdwarfs level 9 (no
// categorizers, lzma) and 2 MiB blocks. A caller that sets its own compression
// or block size keeps them. Applied by archive_directory.
inline constexpr std::uintmax_t kSmallArchiveBytes = 100ULL * 1024 * 1024; // 100
                                                                           // MiB
inline constexpr const char* kSmallArchiveCompression =
        "lzma:level=9:extreme:mf=bt4:nice=273:dict_size=26";
inline constexpr unsigned kSmallArchiveBlockSizeBits = 21; // 2 MiB (2^21 bytes)

// A snapshot of an archive being written, passed to create_options::on_progress.
// Only public information: the writer's internal counters are not visible to
// callers, so progress is the archive file's size so far.
struct create_progress {
	std::uint64_t bytes_written = 0;      // size of the archive file being
	                                      // written so far
	std::chrono::milliseconds elapsed{0}; // time since the write began
	bool final = false; // true for the last call, after the writer has
	                    // finished
};

enum class create_preset {
	level7, // mkdwarfs -l 7: the categorized default
	level9, // mkdwarfs -l 9: lzma data and metadata, no categorizers
};

struct create_options {
	std::string compression{kDefaultCompression};    // data blocks
	unsigned block_size_bits{kDefaultBlockSizeBits}; // block size as a power
	                                                 // of two (19 = 512 KiB)
	// Messages from the archive writer (dwarfs's own log), one per line.
	// Null: silent.
	std::ostream* log = nullptr;
	// Called about every progress_interval while writing, and once more
	// when done (create_progress::final).
	std::function<void(const create_progress&)> on_progress;
	std::chrono::milliseconds progress_interval{2000};
	// Which of mkdwarfs's presets the archive follows. Level 7 is the
	// default; level 9 is the small-archive preset: no categorizers, so no
	// per-category settings.
	create_preset preset = create_preset::level7;
	// Every inode gets this time (Unix seconds), as mkdwarfs --set-time.
	// Empty: the files' own times.
	std::optional<std::uint64_t> timestamp{};
};

enum class create_error {
	source_missing, // the source is not an existing directory (or nothing
	                // is mounted there)
	tool_failed,    // the writer failed, e.g. an unknown compression option
	                // (see the diagnostic stream)
	io,             // the output could not be written or renamed
	unsupported_platform, // needs the dwarfs writer, which this build does
	                      // not include
	already_exists        // the output file exists; nothing was written
};

// Builds an archive of the host directory `source_dir`, in-process with the
// dwarfs writer (no mkdwarfs binary). It writes to `<output>.tmp` and renames
// it to `output` on success, so a failed run never leaves a partial archive at
// `output`.
[[nodiscard]] std::expected<void, create_error> create_archive(
        const std::filesystem::path& source_dir,
        const std::filesystem::path& output, const create_options& options = {});

} // namespace rwz

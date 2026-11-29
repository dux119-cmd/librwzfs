#include "rwzfs/archive/dwarfs_backend.h"

#include <dwarfs/reader/filesystem_options.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace rwz::archive {

namespace {

kind kind_of(const dwarfs::reader::inode_view& iv)
{
	if (iv.is_directory()) {
		return kind::directory;
	}
	if (iv.is_regular_file()) {
		return kind::file;
	}
	if (iv.is_symlink()) {
		return kind::symlink;
	}
	return kind::other;
}

} // namespace

namespace {

// Read-ahead for sequential reads. Helps `fread` loops; costs one 64 KiB buffer
// per open reader.
constexpr std::size_t kReadAheadBytes    = 256 * 1024;           // 256 KiB
constexpr std::size_t kBlockCacheBytes   = std::size_t{1} << 30; // 1 GiB
constexpr std::size_t kBlockCacheWorkers = 1;

// The reader settings. The block integrity check is verify_integrity: off when
// mounting (faster), on for an archive check. The cache and worker settings are
// explicit, so they do not depend on dwarfs's own defaults.
dwarfs::reader::filesystem_options reader_options(bool verify_integrity)
{
	dwarfs::reader::filesystem_options options{};
	options.inode_reader.readahead                    = kReadAheadBytes;
	options.block_cache.max_bytes                     = kBlockCacheBytes;
	options.block_cache.num_workers                   = kBlockCacheWorkers;
	options.block_cache.disable_block_integrity_check = !verify_integrity;
	return options;
}

} // namespace

dwarfs_backend::dwarfs_backend(const std::filesystem::path& image, bool verify_integrity)
        : fs_(lgr_, os_, image, reader_options(verify_integrity))
{}

std::optional<entry> dwarfs_backend::entry_of(const dwarfs::reader::inode_view& iv) const
{
	std::error_code ec;
	const auto st = fs_.getattr(iv, ec);
	if (ec) {
		return std::nullopt;
	}
	entry e{kind_of(iv),
	        iv.inode_num(),
	        static_cast<std::uint64_t>(st.size()),
	        static_cast<std::uint32_t>(st.mode())};
	e.mtime = static_cast<std::int64_t>(st.mtime());
	return e;
}

std::optional<entry> dwarfs_backend::lookup(std::string_view rel) const
{
	assert(rel.empty() || rel.front() != '/'); // archive paths are relative
	                                           // to the archive root
	const auto dir_entry = fs_.find(rel);
	if (!dir_entry) {
		return std::nullopt;
	}
	return entry_of(dir_entry->inode());
}

std::size_t dwarfs_backend::read(std::uint64_t inode, char* buf, std::size_t count,
                                 std::uint64_t offset, std::error_code& ec) const
{
	assert(inode <= std::numeric_limits<std::uint32_t>::max()); // dwarfs inode
	                                                            // numbers
	                                                            // are 32-bit
	assert(offset <= static_cast<std::uint64_t>(
	                         std::numeric_limits<std::int64_t>::max()));
	return fs_.read(static_cast<std::uint32_t>(inode),
	                buf,
	                count,
	                static_cast<std::int64_t>(offset),
	                ec);
}

std::optional<std::string> dwarfs_backend::link_target(std::string_view rel) const
{
	const auto dir_entry = fs_.find(rel);
	if (!dir_entry) {
		return std::nullopt;
	}
	const auto iv = dir_entry->inode();
	if (!iv.is_symlink()) {
		return std::nullopt;
	}
	std::error_code ec;
	auto target = fs_.readlink(iv, ec);
	if (ec) {
		return std::nullopt;
	}
	return target;
}

std::optional<std::vector<child>> dwarfs_backend::list(std::string_view rel) const
{
	assert(rel.empty() || rel.front() != '/');
	const auto dir_entry = fs_.find(rel);
	if (!dir_entry) {
		return std::nullopt;
	}
	const auto iv = dir_entry->inode();
	if (!iv.is_directory()) {
		return std::nullopt;
	}
	const auto dir = fs_.opendir(iv);
	if (!dir) {
		return std::nullopt;
	}
	std::vector<child> out;
	for (const auto& e : *dir) {
		const auto info = entry_of(e.inode());
		if (!info) {
			return std::nullopt;
		}
		out.push_back(child{e.name(), *info});
	}
	return out;
}

} // namespace rwz::archive

// The Windows metadata wrappers (METADATA-3) over a mounted archive:
// attributes, the read-only round trip through the overlay, handle size and
// refused writes, renames, and a temporary file in an archive folder. Windows
// only; the file compiles to nothing elsewhere. Run by the Windows CI job.
#include <gtest/gtest.h>

#if defined(_WIN32)
#define NOMINMAX // min and max as functions, not the windows.h macros
#include <windows.h>

#include <filesystem>
#include <string>

#include "../fs/test_support.hpp"
#include "../support/fake_backend.hpp"
#include "rwzfs/fs/mount_table.h"
#include "rwzfs/io/win32.h"

namespace fs = std::filesystem;

namespace {

std::wstring wide(const fs::path& p)
{
	return p.wstring();
}

} // namespace

class Win32Metadata : public ::testing::Test {
protected:
	void SetUp() override
	{
		mount_       = dir_.path() / "game";
		auto backend = std::make_shared<fake_backend>();
		backend->add_file("data.bin", "archive"); // 7 bytes
		backend->add_file("other.bin", "other");
		ASSERT_TRUE(rwz::fs::mounts::add(mount_, backend, overlay_.path()));
	}
	void TearDown() override
	{
		rwz::fs::mounts::clear();
	}
	TempDir dir_;
	TempDir overlay_;
	fs::path mount_;
};

TEST_F(Win32Metadata, ArchiveFileAttributes)
{
	const auto file        = wide(mount_ / "data.bin");
	const DWORD attributes = rwz::win32::get_file_attributes(file.c_str());
	ASSERT_NE(attributes, INVALID_FILE_ATTRIBUTES);
	EXPECT_EQ(attributes & FILE_ATTRIBUTE_DIRECTORY, 0u);
	EXPECT_TRUE(rwz::win32::path_file_exists(file.c_str()));
	EXPECT_FALSE(rwz::win32::path_file_exists(
	        wide(mount_ / "missing.bin").c_str()));
}

TEST_F(Win32Metadata, ReadOnlyAttributeGoesThroughTheOverlay)
{
	const auto file = wide(mount_ / "data.bin");
	ASSERT_TRUE(rwz::win32::set_file_attributes(file.c_str(),
	                                            FILE_ATTRIBUTE_READONLY));
	EXPECT_NE(rwz::win32::get_file_attributes(file.c_str()) & FILE_ATTRIBUTE_READONLY,
	          0u);
	ASSERT_TRUE(rwz::win32::set_file_attributes(file.c_str(),
	                                            FILE_ATTRIBUTE_NORMAL));
	EXPECT_EQ(rwz::win32::get_file_attributes(file.c_str()) & FILE_ATTRIBUTE_READONLY,
	          0u);
}

TEST_F(Win32Metadata, ArchiveHandleReportsSizeAndRefusesWrites)
{
	const auto file = wide(mount_ / "data.bin");
	void* handle    = rwz::win32::create_file(file.c_str(),
	                                          GENERIC_READ,
	                                          FILE_SHARE_READ,
	                                          nullptr,
	                                          OPEN_EXISTING,
	                                          FILE_ATTRIBUTE_NORMAL,
	                                          nullptr);
	ASSERT_NE(handle, INVALID_HANDLE_VALUE);
	EXPECT_EQ(rwz::win32::get_file_size(handle, nullptr), 7u);

	unsigned long written = 0; // DWORD, as the wrapper takes
	EXPECT_FALSE(rwz::win32::write_file(handle, "x", 1, &written, nullptr));
	EXPECT_EQ(GetLastError(), ERROR_ACCESS_DENIED);
	EXPECT_FALSE(rwz::win32::set_end_of_file(handle));
	EXPECT_TRUE(rwz::win32::close_handle(handle));
}

TEST_F(Win32Metadata, MoveWithinTheArchiveReplacesOnlyWhenAsked)
{
	const auto from = wide(mount_ / "data.bin");
	const auto to   = wide(mount_ / "other.bin");
	EXPECT_FALSE(rwz::win32::move_file_ex(from.c_str(), to.c_str(), 0));
	EXPECT_EQ(GetLastError(), ERROR_ALREADY_EXISTS);
	EXPECT_TRUE(rwz::win32::move_file_ex(from.c_str(),
	                                     to.c_str(),
	                                     MOVEFILE_REPLACE_EXISTING));
	EXPECT_FALSE(rwz::win32::path_file_exists(from.c_str()));
	EXPECT_TRUE(rwz::win32::path_file_exists(to.c_str()));
}

TEST_F(Win32Metadata, TemporaryFileInAnArchiveFolderIsCreatedInTheOverlay)
{
	wchar_t out[MAX_PATH] = {};
	const auto folder     = wide(mount_);
	const DWORD unique =
	        rwz::win32::get_temp_file_name(folder.c_str(), L"rwz", 0, out);
	ASSERT_NE(unique, 0u);
	EXPECT_TRUE(rwz::win32::path_file_exists(out));
}

#endif // defined(_WIN32)

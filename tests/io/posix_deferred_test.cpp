// Deferred write descriptors: a write-mode open of an archive-only file (no
// O_TRUNC) is deferred, and the file is copied up to the overlay only when a
// call needs the real file. ftruncate, fstat, futimens and lseek must work on
// such a descriptor, and the copy must keep the archive's contents. A fake
// archive, so it runs in both builds.
#include <gtest/gtest.h>

#if !defined(_WIN32)
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <fstream>
#include <string>

#include "../fs/test_support.hpp"
#include "../support/fake_backend.hpp"
#include "rwzfs/fs/mount_table.h"
#include "rwzfs/io/posix.h"

namespace fs = std::filesystem;

namespace {

// Returns the size reported through a descriptor, or -1.
long long size_of(int fd)
{
	struct stat info = {};
	if (rwz::posix::fstat(fd, &info) != 0) {
		return -1;
	}
	return static_cast<long long>(info.st_size);
}

} // namespace

class PosixDeferred : public ::testing::Test {
protected:
	void SetUp() override
	{
		mount_   = dir_.path() / "game";
		backend_ = std::make_shared<fake_backend>();
		backend_->add_file("data.bin", "archive"); // 7 bytes, archive-only
		ASSERT_TRUE(rwz::fs::mounts::add(mount_, backend_, overlay_.path()));
		file_ = (mount_ / "data.bin").string();
	}
	void TearDown() override
	{
		rwz::fs::mounts::clear();
	}
	TempDir dir_;
	TempDir overlay_;
	std::shared_ptr<fake_backend> backend_;
	fs::path mount_;
	std::string file_;
};

// The pattern from the vendored code: the current position, then ftruncate to it.
TEST_F(PosixDeferred, TruncateToCurrentPositionOnAnArchiveOnlyFile)
{
	const int fd = rwz::posix::open(file_.c_str(), O_RDWR, 0);
	ASSERT_GE(fd, 0);
	ASSERT_EQ(rwz::posix::lseek(fd, 4, SEEK_SET), 4);
	const off_t position = rwz::posix::lseek(fd, 0, SEEK_CUR);
	ASSERT_EQ(position, 4);
	EXPECT_EQ(rwz::posix::ftruncate(fd, position), 0) << "errno " << errno;
	EXPECT_EQ(size_of(fd), 4);
	rwz::posix::close(fd);
}

TEST_F(PosixDeferred, TruncationKeepsTheArchiveContentsOfTheKeptPrefix)
{
	const int fd = rwz::posix::open(file_.c_str(), O_RDWR, 0);
	ASSERT_GE(fd, 0);
	ASSERT_EQ(rwz::posix::ftruncate(fd, 3), 0);
	char buffer[8] = {};
	ASSERT_EQ(rwz::posix::lseek(fd, 0, SEEK_SET), 0);
	EXPECT_EQ(rwz::posix::read(fd, buffer, sizeof(buffer)), 3);
	EXPECT_EQ(std::string(buffer, 3), "arc"); // the copy-up copied the
	                                          // archive's bytes, then cut
	                                          // them to 3
	rwz::posix::close(fd);
}

TEST_F(PosixDeferred, TruncateGrowsAnArchiveOnlyFileWithZeros)
{
	const int fd = rwz::posix::open(file_.c_str(), O_RDWR, 0);
	ASSERT_GE(fd, 0);
	EXPECT_EQ(rwz::posix::ftruncate(fd, 10), 0);
	EXPECT_EQ(size_of(fd), 10);
	rwz::posix::close(fd);
}

TEST_F(PosixDeferred, FstatOnADeferredDescriptorReportsTheArchiveSizeWithoutCopyingUp)
{
	const int fd = rwz::posix::open(file_.c_str(), O_WRONLY, 0);
	ASSERT_GE(fd, 0);
	EXPECT_EQ(size_of(fd), 7);
	struct stat info = {};
	ASSERT_EQ(rwz::posix::fstat(fd, &info), 0);
	EXPECT_TRUE(S_ISREG(info.st_mode));
	// fstat only reads: the overlay must not have been written for it.
	EXPECT_FALSE(fs::exists(overlay_.path() / "data" / "data.bin"));
	rwz::posix::close(fd);
}

TEST_F(PosixDeferred, FutimensStillCopiesUpBecauseItModifiesTheFile)
{
	const int fd = rwz::posix::open(file_.c_str(), O_WRONLY, 0);
	ASSERT_GE(fd, 0);
	const struct timespec times[2] = {
	        {1000, 0},
                {1000, 0}
        };
	ASSERT_EQ(rwz::posix::futimens(fd, times), 0);
	EXPECT_TRUE(fs::exists(overlay_.path() / "data" / "data.bin"));
	rwz::posix::close(fd);
}

TEST_F(PosixDeferred, FutimensOnADeferredDescriptorSucceeds)
{
	const int fd = rwz::posix::open(file_.c_str(), O_WRONLY, 0);
	ASSERT_GE(fd, 0);
	const struct timespec times[2] = {
	        {1000, 0},
                {1000, 0}
        };
	EXPECT_EQ(rwz::posix::futimens(fd, times), 0) << "errno " << errno;
	rwz::posix::close(fd);
}

TEST_F(PosixDeferred, AFileAlreadyInTheOverlayTruncatesWithoutDeferral)
{
	{
		const int first = rwz::posix::open(file_.c_str(), O_RDWR, 0);
		ASSERT_GE(first, 0);
		ASSERT_EQ(rwz::posix::ftruncate(first, 5), 0); // now in the
		                                               // overlay
		rwz::posix::close(first);
	}
	const int again = rwz::posix::open(file_.c_str(), O_RDWR, 0);
	ASSERT_GE(again, 0);
	EXPECT_EQ(rwz::posix::ftruncate(again, 2), 0);
	EXPECT_EQ(size_of(again), 2);
	rwz::posix::close(again);
}

TEST_F(PosixDeferred, TruncatingAReadOnlyArchiveDescriptorStillFailsWithEinval)
{
	const int fd = rwz::posix::open(file_.c_str(), O_RDONLY, 0);
	ASSERT_GE(fd, 0);
	errno = 0;
	EXPECT_EQ(rwz::posix::ftruncate(fd, 0), -1);
	EXPECT_EQ(errno, EINVAL);
	rwz::posix::close(fd);
}

TEST_F(PosixDeferred, HostFileTruncationIsUnchanged)
{
	const fs::path host = dir_.path() / "host.bin";
	{
		std::ofstream out(host);
		out << "0123456789";
	}
	const std::string text = host.string();
	const int fd           = rwz::posix::open(text.c_str(), O_RDWR, 0);
	ASSERT_GE(fd, 0);
	ASSERT_EQ(rwz::posix::lseek(fd, 6, SEEK_SET), 6);
	EXPECT_EQ(rwz::posix::ftruncate(fd, rwz::posix::lseek(fd, 0, SEEK_CUR)), 0);
	EXPECT_EQ(size_of(fd), 6);
	rwz::posix::close(fd);
}

#endif // !defined(_WIN32)

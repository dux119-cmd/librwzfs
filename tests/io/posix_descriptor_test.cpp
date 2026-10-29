// The descriptor and metadata calls (METADATA-2): fstat, ftruncate, futimens,
// fsetxattr, getxattr, and the std::filesystem::permissions overload with
// options. Archive files, host files and overlay files. A fake archive, so it
// runs in both builds.
#if !defined(_WIN32) // POSIX calls (glob.h, unistd.h): not on Windows
#include <gtest/gtest.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <fstream>

#include "../fs/test_support.hpp"
#include "../support/fake_backend.hpp"
#include "rwzfs/fs/filesystem.h"
#include "rwzfs/fs/mount_table.h"
#include "rwzfs/io/posix.h"

namespace fs  = std::filesystem;
namespace sfs = std::filesystem;

class PosixDescriptors : public ::testing::Test {
protected:
	void SetUp() override
	{
		mount_       = dir_.path() / "game";
		auto backend = std::make_shared<fake_backend>();
		backend->add_file("data.bin", "archive"); // 7 bytes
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

TEST_F(PosixDescriptors, FstatOnAnArchiveDescriptorReportsTheEntry)
{
	const std::string path = (mount_ / "data.bin").string();
	const int fd           = rwz::posix::open(path.c_str(), O_RDONLY, 0);
	ASSERT_GE(fd, 0);
	struct stat info = {};
	ASSERT_EQ(rwz::posix::fstat(fd, &info), 0);
	EXPECT_EQ(static_cast<long long>(info.st_size), 7);
	EXPECT_TRUE(S_ISREG(info.st_mode));
	EXPECT_EQ(rwz::posix::close(fd), 0);
}

TEST_F(PosixDescriptors, FtruncateOnAnArchiveDescriptorIsEinval)
{
	const std::string path = (mount_ / "data.bin").string();
	const int fd           = rwz::posix::open(path.c_str(), O_RDONLY, 0);
	ASSERT_GE(fd, 0);
	errno = 0;
	EXPECT_EQ(rwz::posix::ftruncate(fd, 0), -1);
	EXPECT_EQ(errno, EINVAL);
	rwz::posix::close(fd);
}

TEST_F(PosixDescriptors, FutimensOnAnArchiveDescriptorIsEperm)
{
	const std::string path = (mount_ / "data.bin").string();
	const int fd           = rwz::posix::open(path.c_str(), O_RDONLY, 0);
	ASSERT_GE(fd, 0);
	const struct timespec times[2] = {
	        {0, 0},
                {0, 0}
        };
	errno = 0;
	EXPECT_EQ(rwz::posix::futimens(fd, times), -1);
	EXPECT_EQ(errno, EPERM);
	rwz::posix::close(fd);
}

TEST_F(PosixDescriptors, ExtendedAttributesOnAnArchiveAreEnotsup)
{
	const std::string path = (mount_ / "data.bin").string();
	const int fd           = rwz::posix::open(path.c_str(), O_RDONLY, 0);
	ASSERT_GE(fd, 0);
	const char value[] = "v";
	errno              = 0;
#if defined(__APPLE__)
	EXPECT_EQ(rwz::posix::fsetxattr(fd, "user.test", value, sizeof(value), 0, 0),
	          -1);
#else
	EXPECT_EQ(rwz::posix::fsetxattr(fd, "user.test", value, sizeof(value), 0),
	          -1);
#endif
	EXPECT_EQ(errno, ENOTSUP);
	char out[8];
	errno = 0;
#if defined(__APPLE__)
	EXPECT_EQ(rwz::posix::getxattr(path.c_str(), "user.test", out, sizeof(out), 0, 0),
	          -1);
	EXPECT_EQ(rwz::posix::setxattr(
	                  path.c_str(), "user.test", value, sizeof(value), 0, 0),
	          -1);
#else
	EXPECT_EQ(rwz::posix::getxattr(path.c_str(), "user.test", out, sizeof(out)),
	          -1);
	EXPECT_EQ(rwz::posix::setxattr(path.c_str(), "user.test", value, sizeof(value), 0),
	          -1);
#endif
	EXPECT_EQ(errno, ENOTSUP);
	rwz::posix::close(fd);
}

TEST_F(PosixDescriptors, FstatAndFtruncateOnAHostDescriptorPassThrough)
{
	const fs::path host = dir_.path() / "host.bin";
	std::ofstream(host) << "0123456789";
	const std::string text = host.string();
	const int fd           = rwz::posix::open(text.c_str(), O_RDWR, 0);
	ASSERT_GE(fd, 0);
	ASSERT_EQ(rwz::posix::ftruncate(fd, 3), 0);
	struct stat info = {};
	ASSERT_EQ(rwz::posix::fstat(fd, &info), 0);
	EXPECT_EQ(static_cast<long long>(info.st_size), 3);
	rwz::posix::close(fd);
}

TEST_F(PosixDescriptors, PermissionsRemoveAndAddGoThroughTheOverlay)
{
	const fs::path file = mount_ / "data.bin";
	std::error_code ec;
	rwz::fs::permissions(file, sfs::perms::owner_write, sfs::perm_options::remove, ec);
	ASSERT_FALSE(ec) << ec.message();
	EXPECT_EQ(rwz::fs::status(file, ec).permissions() & sfs::perms::owner_write,
	          sfs::perms::none);

	rwz::fs::permissions(file, sfs::perms::owner_write, sfs::perm_options::add, ec);
	ASSERT_FALSE(ec) << ec.message();
	EXPECT_NE(rwz::fs::status(file, ec).permissions() & sfs::perms::owner_write,
	          sfs::perms::none);
}

TEST_F(PosixDescriptors, PermissionsReplaceSetsTheBitsExactly)
{
	const fs::path file = mount_ / "data.bin";
	std::error_code ec;
	rwz::fs::permissions(file,
	                     sfs::perms::owner_read | sfs::perms::owner_write,
	                     sfs::perm_options::replace,
	                     ec);
	ASSERT_FALSE(ec) << ec.message();
	EXPECT_EQ(rwz::fs::status(file, ec).permissions() & sfs::perms::group_all,
	          sfs::perms::none);
}

#endif // !defined(_WIN32)

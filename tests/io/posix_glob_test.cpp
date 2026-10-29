// rwz::posix::glob and globfree over a mounted archive: the call a caller makes
// (GLOB_TILDE, sorted results), no matches, and releasing the results. Uses a
// fake archive, so it runs in both builds.
#if !defined(_WIN32) // POSIX calls (glob.h, unistd.h): not on Windows
#include <gtest/gtest.h>

#include <glob.h>

#include <fstream>
#include <string>

#include "../fs/test_support.hpp"
#include "../support/fake_backend.hpp"
#include "rwzfs/fs/mount_table.h"
#include "rwzfs/io/posix.h"

namespace fs = std::filesystem;

class PosixGlob : public ::testing::Test {
protected:
	void SetUp() override
	{
		mount_       = dir_.path() / "game";
		auto backend = std::make_shared<fake_backend>();
		backend->add_file("b.txt", "b");
		backend->add_file("a.txt", "a");
		backend->add_file("data.bin", "d");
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

TEST_F(PosixGlob, TheCallerPatternWithTildeFlagReturnsSortedMatches)
{
	glob_t found              = {};
	const std::string pattern = (mount_ / "*.txt").string();
	const int err = rwz::posix::glob(pattern.c_str(), GLOB_TILDE, nullptr, &found);
	ASSERT_EQ(err, 0);
	ASSERT_EQ(found.gl_pathc, 2u);
	EXPECT_EQ(std::string(found.gl_pathv[0]),
	          (mount_ / "a.txt").generic_string());
	EXPECT_EQ(std::string(found.gl_pathv[1]),
	          (mount_ / "b.txt").generic_string());
	rwz::posix::globfree(&found);
}

TEST_F(PosixGlob, NoMatchIsReportedAndFreesCleanly)
{
	glob_t found              = {};
	const std::string pattern = (mount_ / "*.none").string();
	EXPECT_EQ(rwz::posix::glob(pattern.c_str(), GLOB_TILDE, nullptr, &found),
	          GLOB_NOMATCH);
	rwz::posix::globfree(&found); // was a crash: the struct was not valid
	                              // after the failed call
}

TEST_F(PosixGlob, AFailedCallLeavesTheStructFreeable)
{
	glob_t found = {};
	// GLOB_APPEND is not supported for archive paths: the call fails, and
	// the struct must still be releasable.
	const std::string pattern = (mount_ / "*.txt").string();
	EXPECT_NE(rwz::posix::glob(pattern.c_str(), GLOB_APPEND, nullptr, &found), 0);
	rwz::posix::globfree(&found);
}

TEST_F(PosixGlob, HostPatternsStillWork)
{
	const fs::path host = dir_.path() / "host";
	fs::create_directories(host);
	std::ofstream(host / "x.cfg") << "x";
	const std::string pattern = (host / "*.cfg").string();
	glob_t found              = {};
	ASSERT_EQ(rwz::posix::glob(pattern.c_str(), GLOB_TILDE, nullptr, &found), 0);
	ASSERT_EQ(found.gl_pathc, 1u);
	rwz::posix::globfree(&found);
}

#endif // !defined(_WIN32)

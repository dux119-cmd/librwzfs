#include "../support/platform_paths.hpp"
#include <gtest/gtest.h>

#include <filesystem>

#include "rwzfs/revise.h"

namespace fs = std::filesystem;

TEST(RevisionName, FirstRevisionAppendsRev1)
{
	EXPECT_EQ(rwz::next_revision_name("archive.dwarfs"), "archive-rev1.dwarfs");
	EXPECT_EQ(rwz::next_revision_name(fs::path(HOST_ROOT "data/archive.dwarfs")),
	          "archive-rev1.dwarfs");
}

TEST(RevisionName, RevisionBumpsExistingNumber)
{
	EXPECT_EQ(rwz::next_revision_name("archive-rev1.dwarfs"),
	          "archive-rev2.dwarfs");
	EXPECT_EQ(rwz::next_revision_name("archive-rev9.dwarfs"),
	          "archive-rev10.dwarfs");
}

TEST(RevisionName, ExtensionStartsAtFirstDot)
{
	EXPECT_EQ(rwz::next_revision_name("my.data.dwarfs"), "my-rev1.data.dwarfs");
}

TEST(RevisionName, NonRevisionSuffixIsKept)
{
	EXPECT_EQ(rwz::next_revision_name("report-rev.dwarfs"),
	          "report-rev-rev1.dwarfs");
	EXPECT_EQ(rwz::next_revision_name("archive-revx.dwarfs"),
	          "archive-revx-rev1.dwarfs");
}

TEST(RevisionName, OverflowingNumberIsNotARevision)
{
	EXPECT_EQ(rwz::next_revision_name("archive-rev99999999999999999999999.dwarfs"),
	          "archive-rev99999999999999999999999-rev1.dwarfs");
}

TEST(RevisionName, MaximumNumberIsNotIncrementedPastRange)
{
	EXPECT_EQ(rwz::next_revision_name("archive-rev18446744073709551615.dwarfs"),
	          "archive-rev18446744073709551615-rev1.dwarfs");
}

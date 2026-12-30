/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../client/lobby/SaveReading.h"
#include "../../lib/serializer/CLoadFile.h"

namespace saveReadingTest
{

namespace
{
using saveReading::Outcome;

constexpr int CURRENT = static_cast<int>(ESerializationVersion::CURRENT);
constexpr int MINIMAL = static_cast<int>(ESerializationVersion::MINIMAL);

/// Reads a file with the header of a save in the given format
saveReading::Result readFormat(int format, const std::string & magic = "VCMI")
{
	const auto path = boost::filesystem::temp_directory_path() / boost::filesystem::unique_path("nh-save-reading-%%%%-%%%%");
	{
		std::ofstream output(path.c_str(), std::ios::binary);
		output.write(magic.data(), magic.size());
		output.write(reinterpret_cast<const char *>(&format), sizeof(format));
		output.write(SAVEGAME_MAGIC.data(), SAVEGAME_MAGIC.size());
	}
	const auto result = saveReading::attempt([&path]() { CLoadFile file(path, nullptr); });
	boost::filesystem::remove(path);
	return result;
}
}

TEST(SaveReading, ASaveOfANewerVersionIsKnownAsSuch)
{
	const auto next = readFormat(CURRENT + 1);
	EXPECT_EQ(next.outcome, Outcome::NEWER);
	EXPECT_EQ(next.format, CURRENT + 1);
	EXPECT_EQ(readFormat(CURRENT + 500).outcome, Outcome::NEWER);
}

TEST(SaveReading, OnlyAFormatBelowTheMinimumIsOutdated)
{
	const auto old = readFormat(MINIMAL - 1);
	EXPECT_EQ(old.outcome, Outcome::OUTDATED);
	EXPECT_EQ(old.format, MINIMAL - 1);
	EXPECT_EQ(readFormat(MINIMAL).outcome, Outcome::READ);
	EXPECT_EQ(readFormat(CURRENT).outcome, Outcome::READ);
}

TEST(SaveReading, ADamagedFileIsNeitherNewerNorOutdated)
{
	EXPECT_EQ(readFormat(CURRENT, "????").outcome, Outcome::UNREADABLE);
	EXPECT_EQ(readFormat(0).outcome, Outcome::UNREADABLE);
	EXPECT_EQ(readFormat(-5).outcome, Outcome::UNREADABLE);
}

TEST(SaveReading, TheCaseDoesNotDependOnTheMessage)
{
	const auto misleading = saveReading::attempt([]() { throw std::runtime_error("this save predates the current New Horizons rules"); });
	EXPECT_EQ(misleading.outcome, Outcome::UNREADABLE);
}
}

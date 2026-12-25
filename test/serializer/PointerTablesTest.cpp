/*
 * PointerTablesTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../../lib/bonuses/Propagators.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/serializer/PointerTables.h"

namespace
{
using Shared = std::vector<std::shared_ptr<CPropagatorNodeType>>;

/// Every object twice, so that the second mention is written as a reference to the first.
Shared packet(size_t objects)
{
	Shared result;
	for(size_t i = 0; i < objects; ++i)
		result.push_back(std::make_shared<CPropagatorNodeType>(i % 2 ? BonusNodeType::HERO : BonusNodeType::PLAYER));
	for(size_t i = 0; i < objects; ++i)
		result.push_back(result[i]);
	return result;
}

/// As a connection does it: the tables are emptied after every packet.
std::vector<std::byte> written(CMemorySerializer & stream, const Shared & packet)
{
	stream.oser & packet;
	stream.oser.clear();
	return stream.extractBuffer();
}

void expectSameObjects(const Shared & actual, const Shared & expected)
{
	ASSERT_EQ(actual.size(), expected.size());
	const size_t objects = expected.size() / 2;
	for(size_t i = 0; i < objects; ++i)
	{
		ASSERT_NE(actual[i], nullptr);
		EXPECT_EQ(actual[i]->getPropagatorType(), expected[i]->getPropagatorType());
		EXPECT_EQ(actual[i], actual[objects + i]) << "the second mention is the same object";
		EXPECT_EQ(actual[i].use_count(), 2);
	}
}
}

TEST(PointerTables, repeatedPacketsAreWrittenIdenticallyAlsoAfterALargeOne)
{
	const auto small = packet(3), large = packet(5000);
	CMemorySerializer untouched, stream;
	const auto expected = written(untouched, small);
	EXPECT_EQ(written(stream, small), expected);
	EXPECT_EQ(written(stream, small), expected);
	const auto first = written(stream, large);
	EXPECT_EQ(written(stream, small), expected);
	EXPECT_EQ(written(stream, small), expected);
	EXPECT_EQ(written(stream, large), first);
}

TEST(PointerTables, smallPacketsAfterALargeOneResolveTheirReferences)
{
	CMemorySerializer writer;
	CMemorySerializer reader;
	for(const size_t objects : {3, 5000, 3, 1, 40})
	{
		const auto sent = packet(objects);
		const auto bytes = written(writer, sent);
		reader.extractBuffer();
		reader.write(bytes.data(), static_cast<unsigned>(bytes.size()));
		Shared received;
		reader.iser & received;
		reader.iser.clear();
		expectSameObjects(received, sent);
	}
}

TEST(PointerTables, aTableThatGrewIsReplacedAndASmallOneKept)
{
	std::unordered_map<int, int> table;
	table.emplace(1, 1);
	const auto buckets = table.bucket_count();
	pointerTables::forget(table);
	EXPECT_TRUE(table.empty());
	EXPECT_EQ(table.bucket_count(), buckets);
	for(int i = 0; i < 5000; ++i)
		table.emplace(i, i);
	pointerTables::forget(table);
	EXPECT_TRUE(table.empty());
	EXPECT_LT(table.bucket_count(), 256u);
}

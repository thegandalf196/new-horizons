/*
 * CNhArtLoaderTest.cpp, part of VCMI engine
 *
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"

#include "../../lib/filesystem/CNhArtLoader.h"
#include "../../lib/filesystem/NhArtSha256.h"
#include "../../lib/ExceptionsCommon.h"
#include "../../lib/filesystem/NhArtNativePath.h"
#include "../../lib/filesystem/NhArtObsoleteCache.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/filesystem/CInputStream.h"
#include "../../lib/texts/TextOperations.h"

#include <array>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <future>
#include <limits>

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace test
{
namespace
{
using Bytes = std::vector<ui8>;

struct Payload
{
	std::string name;
	Bytes data;
};

struct Archive
{
	Bytes data;
	size_t indexOffset;
	std::vector<size_t> records;
};

void putLE(Bytes & bytes, size_t at, ui64 value, size_t width)
{
	for(size_t i = 0; i < width; ++i)
		bytes.at(at + i) = static_cast<ui8>(value >> (8 * i));
}

void appendLE(Bytes & bytes, ui64 value, size_t width)
{
	const auto at = bytes.size();
	bytes.resize(at + width);
	putLE(bytes, at, value, width);
}

Archive makeArchive(std::vector<Payload> payloads, const std::function<void(std::string &)> & editManifest = {})
{
	// Genuine synthetic self-contained manifest and record hashes. Original
	// requested rows retain their record indices; metadata is appended last.
	std::erase_if(payloads,[](const auto & row){return row.name==".nhart/manifest.json";});
	std::string metadata="{\"format\":1,\"entries\":[";
	for(size_t i=0;i<payloads.size();++i)
	{
		if(i)metadata+=",";
		// Malformed-name fixtures may contain arbitrary bytes; they are rejected
		// by index admission before their intentionally irrelevant JSON is read.
		metadata+="{\"resource\":\""+payloads[i].name+"\",\"size\":"+std::to_string(payloads[i].data.size())
			+",\"sha256\":\""+nhart::hex(nhart::sha256(payloads[i].data))+"\"}";
	}
	metadata+="]}";
	if(editManifest)
		editManifest(metadata);
	payloads.push_back({".nhart/manifest.json",Bytes(metadata.begin(),metadata.end())});
	Archive archive;
	archive.data.resize(32);
	const std::array<ui8, 8> magic{'N', 'H', 'A', 'R', 'T', '\r', '\n', 0x1a};
	std::copy(magic.begin(), magic.end(), archive.data.begin());
	putLE(archive.data, 8, 1, 4);
	std::vector<size_t> offsets;
	for(const auto & payload : payloads)
	{
		offsets.push_back(archive.data.size());
		archive.data.insert(archive.data.end(), payload.data.begin(), payload.data.end());
	}
	archive.indexOffset = archive.data.size();
	putLE(archive.data, 16, archive.indexOffset, 8);
	putLE(archive.data, 24, payloads.size(), 8);
	for(size_t i = 0; i < payloads.size(); ++i)
	{
		archive.records.push_back(archive.data.size());
		appendLE(archive.data, payloads[i].name.size(), 4);
		appendLE(archive.data, 0, 4);
		appendLE(archive.data, offsets[i], 8);
		appendLE(archive.data, payloads[i].data.size(), 8);
		const auto digest=nhart::sha256(payloads[i].data);
		archive.data.insert(archive.data.end(),digest.begin(),digest.end());
		archive.data.insert(archive.data.end(), payloads[i].name.begin(), payloads[i].name.end());
	}
	return archive;
}

Bytes syntheticPng()
{
	// Original synthetic one-pixel RGBA PNG, no external game artwork.
	return {0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d,
		0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01,
		0x08, 0x06, 0x00, 0x00, 0x00, 0x1f, 0x15, 0xc4, 0x89, 0x00, 0x00, 0x00,
		0x0d, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0xd0, 0x0a, 0x6c, 0xf9,
		0x0f, 0x00, 0x03, 0xa7, 0x01, 0xff, 0xb5, 0xb3, 0x99, 0x8c, 0x00, 0x00,
		0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
}

Bytes syntheticDef()
{
	// One original, uncompressed one-pixel DEF frame: header, palette,
	// group0, one13-byte frame name, offset and32-byte sprite header.
	Bytes bytes;
	for(const auto value : {0x47, 1, 1, 1})
		appendLE(bytes, value, 4);
	bytes.insert(bytes.end(), 256 * 3, 42);
	for(const auto value : {0, 1, 0, 0})
		appendLE(bytes, value, 4);
	bytes.insert(bytes.end(), 13, 0);
	appendLE(bytes, bytes.size() + 4, 4);
	for(const auto value : {1, 0, 1, 1, 1, 1, 0, 0})
		appendLE(bytes, value, 4);
	bytes.push_back(10);
	return bytes;
}

Bytes readAll(CInputStream & stream)
{
	auto [buffer, size] = stream.readAll();
	return Bytes(buffer.get(), buffer.get() + size);
}
}

class CNhArtLoaderTest : public ::testing::Test
{
	boost::filesystem::path directory;
	unsigned int nextFile = 0;
protected:
	boost::filesystem::path cacheRoot() const { return directory/"cache"; }
	void SetUp() override
	{
		directory = boost::filesystem::temp_directory_path()
			/ boost::filesystem::unique_path("vcmi-nhart-test-%%%%-%%%%-%%%%");
		ASSERT_TRUE(boost::filesystem::create_directory(directory));
	}
	void TearDown() override
	{
		boost::filesystem::remove_all(directory);
	}
	boost::filesystem::path write(const Bytes & data)
	{
		const auto path = directory / (std::to_string(nextFile++) + ".nhart");
		std::ofstream file(path.string(), std::ios::binary);
		file.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
		file.close();
		if(!file)
			throw std::runtime_error("Failed to write synthetic NHART fixture");
		return path;
	}
	void reject(const Bytes & bytes)
	{
		const auto path = write(bytes);
		EXPECT_THROW(CNhArtLoader("", path), DataLoadingException);
	}
};

TEST_F(CNhArtLoaderTest, PngAndDefRemainExactBytesWithCaseAndTypeNamespaces)
{
	const auto png = syntheticPng();
	const auto def = syntheticDef();
	const auto path = write(makeArchive({{"Art/Same.png", png}, {"Art/Same.def", def}}).data);
	CNhArtLoader loader("Mount/", path);
	EXPECT_EQ(loader.getMountPoint(), "Mount/");
	const ResourcePath image("mount/art/same", EResType::IMAGE);
	const ResourcePath animation("MOUNT/ART/SAME", EResType::ANIMATION);
	ASSERT_TRUE(loader.existsResource(image));
	ASSERT_TRUE(loader.existsResource(animation));
	EXPECT_FALSE(loader.existsResource(ResourcePath("Art/Same.png")));
	EXPECT_EQ(readAll(*loader.load(image)), png);
	EXPECT_EQ(readAll(*loader.load(animation)), def);
	EXPECT_THROW(loader.load(ResourcePath("Mount/Art/Absent.png")), std::out_of_range);
	EXPECT_EQ(loader.getFilteredFiles([](const auto & r) { return r.getType() == EResType::IMAGE; }),
		(std::unordered_set<ResourcePath>{image}));
	EXPECT_EQ(loader.getFullFileURI(image), TextOperations::filesystemPathToUtf8(path) + "/Art/Same.png");
	EXPECT_EQ(loader.getLastWriteTime(image), boost::filesystem::last_write_time(path));
}

TEST_F(CNhArtLoaderTest, ReadsSeeksAndSkipsStayWithinPayload)
{
	CNhArtLoader loader("", write(makeArchive({{"first.png", {1, 2, 3}}, {"second.png", {9, 8}}}).data));
	auto stream = loader.load(ResourcePath("first.png"));
	std::array<ui8, 8> buffer{};
	EXPECT_EQ(stream->getSize(), 3);
	EXPECT_EQ(stream->read(buffer.data(), 8), 3);
	EXPECT_EQ((Bytes(buffer.begin(), buffer.begin() + 3)), (Bytes{1, 2, 3}));
	EXPECT_EQ(buffer[3], 0);
	EXPECT_EQ(stream->tell(), 3);
	EXPECT_EQ(stream->read(buffer.data(), 1), 0);
	EXPECT_EQ(stream->seek(1), 1);
	EXPECT_EQ(stream->read(buffer.data(), 1), 1);
	EXPECT_EQ(buffer[0], 2);
	EXPECT_EQ(stream->skip(-1), -1); // Valid backwards displacement, now at1.
	EXPECT_EQ(stream->tell(), 1);
	EXPECT_EQ(stream->skip(std::numeric_limits<si64>::max()), 2);
	EXPECT_EQ(stream->seek(std::numeric_limits<si64>::max()), 3);
	EXPECT_EQ(stream->seek(-1), -1);
	EXPECT_EQ(stream->skip(std::numeric_limits<si64>::min()), -1);
	EXPECT_EQ(stream->read(buffer.data(), -1), -1);
	EXPECT_EQ(stream->tell(), 3);
	EXPECT_EQ(stream->seek(0), 0);
	EXPECT_EQ(readAll(*stream), (Bytes{1, 2, 3}));
}

TEST_F(CNhArtLoaderTest, EmptyPayloadDoesNotExposeHeaderOrNeighbour)
{
	CNhArtLoader loader("", write(makeArchive({{"empty.png", {}}, {"next.png", {7}}}).data));
	auto stream = loader.load(ResourcePath("empty.png"));
	ui8 sentinel = 99;
	EXPECT_EQ(stream->getSize(), 0);
	EXPECT_EQ(stream->read(&sentinel, 1), 0);
	EXPECT_EQ(sentinel, 99);
	EXPECT_EQ(stream->seek(8), 0);
	EXPECT_EQ(stream->skip(8), 0);
	EXPECT_EQ(stream->tell(), 0);
	CNhArtLoader empty("", write(makeArchive({}).data));
	EXPECT_TRUE(empty.getFilteredFiles([](const auto &) { return true; }).empty());
}

TEST_F(CNhArtLoaderTest, ConcurrentStreamsHaveIndependentPositions)
{
	const auto png = syntheticPng();
	CNhArtLoader loader("", write(makeArchive({{"art.png", png}}).data));
	auto parent = loader.load(ResourcePath("art.png"));
	ASSERT_EQ(parent->seek(5), 5);
	std::vector<std::future<Bytes>> reads;
	for(int i = 0; i < 8; ++i)
		reads.push_back(std::async(std::launch::async, [&loader] {
			auto stream = loader.load(ResourcePath("ART.PNG"));
			Bytes bytes(static_cast<size_t>(stream->getSize()));
			for(auto & byte : bytes)
				if(stream->read(&byte, 1) != 1)
					throw std::runtime_error("Independent stream truncated");
			return bytes;
		}));
	for(auto & read : reads)
		EXPECT_EQ(read.get(), png);
	EXPECT_EQ(parent->tell(), 5);
	EXPECT_EQ(readAll(*parent), png);
}

TEST_F(CNhArtLoaderTest, ManifestIsHiddenAndOrdinaryDotNamesAreResources)
{
	CNhArtLoader loader("", write(makeArchive({{".nhart/manifest.json", {'{', '}'}},
		{"art/.selected.png", {1}}, {"art/caf\xc3\xa9.png", {2}}}).data));
	EXPECT_FALSE(loader.existsResource(ResourcePath(".nhart/manifest.json")));
	EXPECT_EQ(loader.getFilteredFiles([](const auto &) { return true; }).size(), 2u);
	EXPECT_EQ(readAll(*loader.load(ResourcePath("art/.selected.png"))), (Bytes{1}));
	EXPECT_TRUE(loader.existsResource(ResourcePath("art/caf\xc3\xa9.png")));
}

TEST_F(CNhArtLoaderTest, RejectsNoncanonicalReservedManifestAliases)
{
	for(const auto & name : {".NHART/MANIFEST.JSON", ".nhart/manifest.JSON"})
	{
		SCOPED_TRACE(name);
		reject(makeArchive({{name, {'{', '}'}}}).data);
	}
}

TEST_F(CNhArtLoaderTest, RejectsTruncatedHeaderBadMagicVersionAndFlags)
{
	const auto valid = makeArchive({{"image.png", {1}}}).data;
	for(const auto size : {0u, 7u, 31u})
		reject(Bytes(valid.begin(), valid.begin() + size));
	for(const auto field : {0u, 8u, 12u})
	{
		auto malformed = valid;
		malformed[field] ^= 0x40;
		reject(malformed);
	}
}

TEST_F(CNhArtLoaderTest, RejectsHeaderIndexBoundsAndImpossibleCounts)
{
	const auto valid = makeArchive({{"image.png", {1}}}).data;
	for(const auto offset : {ui64{0}, ui64{31}, ui64{valid.size() + 1}, std::numeric_limits<ui64>::max()})
	{
		auto malformed = valid;
		putLE(malformed, 16, offset, 8);
		reject(malformed);
	}
	for(const auto count : {ui64{3}, ui64{1000001}, std::numeric_limits<ui64>::max()})
	{
		auto malformed = valid;
		putLE(malformed, 24, count, 8);
		reject(malformed);
	}
}

TEST_F(CNhArtLoaderTest, RejectsTruncatedIndexNamesReservedBitsAndTrailingBytes)
{
	const auto valid = makeArchive({{"image.png", {1}}});
	for(const auto size : {valid.indexOffset + 55, valid.data.size() - 1})
		reject(Bytes(valid.data.begin(), valid.data.begin() + size));
	for(const auto length : {ui64{0}, ui64{4097}, std::numeric_limits<ui64>::max()})
	{
		auto malformed = valid.data;
		putLE(malformed, valid.records[0], length, 4);
		reject(malformed);
	}
	auto malformed = valid.data;
	putLE(malformed, valid.records[0] + 4, 1, 4);
	reject(malformed);
	malformed = valid.data;
	malformed.push_back(0);
	reject(malformed);
}

TEST_F(CNhArtLoaderTest, RejectsPayloadHeaderIndexCrossingAndUnsignedOverflow)
{
	const auto valid = makeArchive({{"image.png", {1, 2}}});
	for(const auto offset : {ui64{31}, ui64{valid.indexOffset + 1}, std::numeric_limits<ui64>::max()})
	{
		auto malformed = valid.data;
		putLE(malformed, valid.records[0] + 8, offset, 8);
		reject(malformed);
	}
	for(const auto length : {ui64{3}, std::numeric_limits<ui64>::max()})
	{
		auto malformed = valid.data;
		putLE(malformed, valid.records[0] + 16, length, 8);
		reject(malformed);
	}
}

TEST_F(CNhArtLoaderTest, RejectsOverlappingNonemptyPayloadsButAllowsAdjacency)
{
	const auto valid = makeArchive({{"first.png", {1, 2}}, {"second.png", {3, 4}}});
	EXPECT_NO_THROW(CNhArtLoader("", write(valid.data)));
	auto malformed = valid.data;
	putLE(malformed, valid.records[1] + 8, 33, 8);
	reject(malformed);
}

TEST_F(CNhArtLoaderTest, RejectsNormalizedCaseAndImageExtensionCollisions)
{
	for(const auto & other : {"art/IMAGE.PNG", "Art/Image.pcx", "Art/Image.jpg"})
	{
		SCOPED_TRACE(other);
		reject(makeArchive({{"Art/Image.png", {1}}, {other, {2}}}).data);
	}
}

TEST_F(CNhArtLoaderTest, RejectsTraversalAbsoluteAndMalformedUtf8Names)
{
	const std::vector<std::string> names{"", "/image.png", "../image.png", "art/../image.png",
		"art/./image.png", "art//image.png", "art/image.png/", "C:/image.png", "art\\image.png",
		std::string("art/\0image.png", 14), "art/\xc0\xaf.png", "art/\xed\xa0\x80.png", "art/\xf4\x90\x80\x80.png", "art/\xc3.png"};
	for(const auto & name : names)
	{
		SCOPED_TRACE(name);
		reject(makeArchive({{name, {1}}}).data);
	}
}

TEST_F(CNhArtLoaderTest, Sha256PublishedKnownVectorsAndChunkBoundary)
{
	const auto digest=[](const std::string & value){return nhart::hex(nhart::sha256(std::span<const ui8>(reinterpret_cast<const ui8 *>(value.data()),value.size())));};
	EXPECT_EQ(digest(""),"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
	EXPECT_EQ(digest("abc"),"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
	EXPECT_EQ(digest("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),"248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
	const std::string million(1000000,'a');
	EXPECT_EQ(digest(million),"cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
	std::istringstream stream(million);
	EXPECT_EQ(nhart::hex(nhart::sha256(stream,million.size())),digest(million));
}

TEST_F(CNhArtLoaderTest, FileChangesWhileInUseNeverChangeWhatIsRead)
{
	const auto archive = makeArchive({{"art.png", syntheticPng()}, {"art.def", syntheticDef()}, {"empty.png", {}}});
	const auto path = write(archive.data);
	const CNhArtLoader loader("", path);
	const auto openStream = loader.load(ResourcePath("art.png"));
	const auto expectOriginal = [&]()
	{
		EXPECT_EQ(readAll(*openStream), syntheticPng());
		EXPECT_EQ(readAll(*loader.load(ResourcePath("art.png"))), syntheticPng());
		EXPECT_EQ(readAll(*loader.load(ResourcePath("art.def"))), syntheticDef());
		EXPECT_NO_THROW(loader.getLastWriteTime(ResourcePath("art.png")));
	};
	std::ofstream(path.string(), std::ios::binary | std::ios::trunc) << std::string(archive.data.size(), 'x');
	expectOriginal();
	boost::filesystem::resize_file(path, 40);
	expectOriginal();
	EXPECT_THROW(CNhArtLoader("", path), DataLoadingException); // A new mount never mixes two packages.
	ASSERT_TRUE(boost::filesystem::remove(path));
	expectOriginal();
}

TEST_F(CNhArtLoaderTest, BothMountScopesShareThePackWithoutCollapsingIdentities)
{
	const auto path=write(makeArchive({{"DATA/value.json",{1,2}}}).data);
	CNhArtLoader builtin("",path);
	CNhArtLoader mod("MODS/NEW-HORIZONS/",path);
	EXPECT_TRUE(builtin.existsResource(ResourcePath("DATA/value.json")));
	EXPECT_TRUE(mod.existsResource(ResourcePath("MODS/NEW-HORIZONS/DATA/value.json")));
	EXPECT_FALSE(mod.existsResource(ResourcePath("DATA/value.json")));
	EXPECT_EQ(readAll(*builtin.load(ResourcePath("DATA/value.json"))),readAll(*mod.load(ResourcePath("MODS/NEW-HORIZONS/DATA/value.json"))));
}

TEST_F(CNhArtLoaderTest, RejectsAnyDamagedPayloadManifestOrDigest)
{
	const auto archive=makeArchive({{"image.png",{1,2,3}},{"other.def",syntheticDef()}});
	for(size_t at=32;at<archive.indexOffset;++at) // Every payload byte, the embedded manifest included.
	{
		auto corrupt=archive.data;
		corrupt[at]^=1;
		reject(corrupt);
	}
	for(const auto record:archive.records)
	{
		auto corrupt=archive.data;
		corrupt[record+24]^=1;
		reject(corrupt);
	}
}

TEST_F(CNhArtLoaderTest, RejectsManifestThatDisagreesWithTheIndex)
{
	// Every checksum is right here, so only the comparison of the two inventories can object.
	const std::vector<Payload> payloads{{"image.png",{1,2,3}},{"other.png",{4}}};
	const auto digest=nhart::hex(nhart::sha256(Bytes{4}));
	const std::string row="{\"resource\":\"other.png\",\"size\":1,\"sha256\":\""+digest+"\"}";
	const auto rejectEdited=[&](const std::string & from,const std::string & to)
	{
		const auto path=write(makeArchive(payloads,[&](std::string & manifest)
		{
			const auto at=manifest.find(from);
			ASSERT_NE(at,std::string::npos) << from;
			manifest.replace(at,from.size(),to);
		}).data);
		try
		{
			CNhArtLoader loader("",path);
			ADD_FAILURE() << "Accepted a manifest with " << to << " in place of " << from;
		}
		catch(const DataLoadingException & error)
		{
			EXPECT_NE(std::string(error.what()).find("manifest inventory"),std::string::npos) << error.what();
		}
	};
	EXPECT_NO_THROW(CNhArtLoader("",write(makeArchive(payloads,[](std::string &){}).data)));
	rejectEdited("other.png","third.png");
	rejectEdited("\"size\":1","\"size\":2");
	rejectEdited(digest,nhart::hex(nhart::sha256(Bytes{5})));
	rejectEdited(","+row,"");
	rejectEdited(row,row+","+row);
	rejectEdited("image.png","other.png"); // Two rows for one entry, none for the other.
}

TEST_F(CNhArtLoaderTest, RejectsPackTruncatedAnywhere)
{
	const auto archive=makeArchive({{"image.png",{1,2,3}},{"other.png",{4}}});
	for(size_t size=0;size<archive.data.size();++size)
		reject(Bytes(archive.data.begin(),archive.data.begin()+size));
}

TEST_F(CNhArtLoaderTest, DamageIsReportedWithTheFileAndTheRemedy)
{
	auto archive=makeArchive({{"image.png",{1,2,3}}});
	archive.data[32]^=1;
	const auto path=write(archive.data);
	try
	{
		CNhArtLoader loader("",path);
		FAIL() << "A damaged package was accepted";
	}
	catch(const DataLoadingException & error)
	{
		const std::string message=error.what();
		EXPECT_NE(message.find(path.filename().string()),std::string::npos);
		EXPECT_NE(message.find("checksum mismatch in image.png"),std::string::npos);
		EXPECT_NE(message.find("extract the complete New Horizons package again"),std::string::npos);
	}
}

TEST_F(CNhArtLoaderTest, PackThatDisappearedOrCannotBeReadIsReportedPlainly)
{
	const auto message=[](const boost::filesystem::path & path)
	{
		try
		{
			CNhArtLoader loader("",path);
		}
		catch(const DataLoadingException & error)
		{
			return std::string(error.what());
		}
		return std::string("accepted");
	};
	// Security software can take the file away after the game found it and before it is opened.
	const auto path=write(makeArchive({{"image.png",{1}}}).data);
	boost::filesystem::remove(path);
	EXPECT_NE(message(path).find("'"+path.filename().string()+"' could not be read"),std::string::npos) << message(path);

	// The same between the two mounts of one start, while the first is in use.
	const auto shared=write(makeArchive({{"image.png",{2}}}).data);
	const CNhArtLoader first("",shared);
	boost::filesystem::remove(shared);
	EXPECT_NE(message(shared).find("could not be read"),std::string::npos) << message(shared);
	EXPECT_EQ(readAll(*first.load(ResourcePath("image.png"))),(Bytes{2}));

	boost::filesystem::create_directory(shared);
	EXPECT_NE(message(shared).find(shared.filename().string()),std::string::npos) << message(shared);
}

TEST_F(CNhArtLoaderTest, RejectsWindowsDeviceTrailingDotSpaceAndControlNames)
{
	for(const auto & name:{"CON.png","art/NUL.json","LPT9.png","COM1.def","bad./art.png","bad /art.png","bad\x01.png"})
		reject(makeArchive({{name,{1}}}).data);
}

#ifndef _WIN32
TEST_F(CNhArtLoaderTest, DeveloperArchiveSymlinkResolvesToItsSource)
{
	const auto source=write(makeArchive({{"image.png",{1,2}}}).data);
	const auto alias=source.parent_path()/"linked.nhart";
	boost::filesystem::create_symlink(source,alias);
	CNhArtLoader loader("",alias);
	EXPECT_EQ(readAll(*loader.load(ResourcePath("image.png"))),(Bytes{1,2}));
	EXPECT_EQ(loader.getFullFileURI(ResourcePath("image.png")),TextOperations::filesystemPathToUtf8(alias)+"/image.png");
}

TEST_F(CNhArtLoaderTest, RejectsHardLinkedPack)
{
	const auto path=write(makeArchive({{"image.png",{1}}}).data);
	boost::filesystem::create_hard_link(path,path.parent_path()/"second-name.nhart");
	EXPECT_THROW(CNhArtLoader("",path),DataLoadingException);
}
#endif

TEST_F(CNhArtLoaderTest, EveryCommittedPayloadIsReadExactlyFromManyThreads)
{
	const auto archive=CResourceHandler::get("initial")->getResourceName(ResourcePath("Mods/new-horizons/NewHorizons.nhart",EResType::ARCHIVE_NHART));
	ASSERT_TRUE(archive.has_value());
	const CNhArtLoader loader("",*archive);
	EXPECT_FALSE(loader.existsResource(ResourcePath(".nhart/manifest.json")));

	// An index reader of its own, so the loader is not compared with itself.
	std::ifstream file(archive->string(),std::ios::binary);
	const Bytes pack((std::istreambuf_iterator<char>(file)),{});
	const auto number=[&pack](size_t at,size_t width)
	{
		ui64 value=0;
		for(size_t i=0;i<width;++i)
			value|=static_cast<ui64>(pack.at(at+i))<<(8*i);
		return static_cast<size_t>(value);
	};
	struct Expected
	{
		ResourcePath resource;
		size_t offset;
		size_t size;
	};
	std::vector<Expected> expected;
	for(size_t at=number(16,8),left=number(24,8);left>0;--left)
	{
		const auto nameSize=number(at,4);
		const std::string name(pack.begin()+at+56,pack.begin()+at+56+nameSize);
		if(name!=".nhart/manifest.json")
			expected.push_back({ResourcePath(name),number(at+8,8),number(at+16,8)});
		at+=56+nameSize;
	}
	ASSERT_GT(expected.size(),1000u);
	EXPECT_EQ(loader.getFilteredFiles([](const auto &){return true;}).size(),expected.size());

	std::vector<std::future<size_t>> readers;
	for(size_t thread=0;thread<8;++thread)
		readers.push_back(std::async(std::launch::async,[&,thread]
		{
			size_t different=0;
			for(size_t i=0;i<expected.size();++i)
			{
				const auto & entry=expected[(i+thread*expected.size()/8)%expected.size()];
				const auto bytes=readAll(*loader.load(entry.resource));
				different+=bytes.size()!=entry.size || !std::equal(bytes.begin(),bytes.end(),pack.begin()+entry.offset);
			}
			return different;
		}));
	for(auto & reader:readers)
		EXPECT_EQ(reader.get(),0u);
}

/// The layout that versions with an extracted cache left behind.
class NhArtObsoleteCacheTest : public CNhArtLoaderTest
{
protected:
	const std::string finished=std::string(63,'a')+"1";
	boost::filesystem::path artRoot() const { return cacheRoot()/"new-horizons-art"; }

	// Some of these paths exceed MAX_PATH, so the test also needs the extended Windows syntax.
	static std::filesystem::path native(const boost::filesystem::path & path)
	{
		return nhart::detail::nativeCachePath(path.native());
	}
	static bool exists(const boost::filesystem::path & path) { return std::filesystem::exists(native(path)); }
	static void put(const boost::filesystem::path & path,const std::string & content)
	{
		std::filesystem::create_directories(native(path.parent_path()));
		std::ofstream(native(path),std::ios::binary) << content;
		ASSERT_TRUE(exists(path));
	}
	static void putCache(const boost::filesystem::path & cache,size_t payloads=3,size_t listed=2)
	{
		std::string rows;
		for(size_t i=0;i<listed;++i)
			rows+=(i ? ",{\"resource\":\"" : "{\"resource\":\"")+std::to_string(i)+".png\"}";
		put(cache/"payload-0","{\"format\":1,\"entries\":["+rows+"]}");
		for(size_t i=1;i<payloads;++i)
			put(cache/("payload-"+std::to_string(i)),"art");
	}
	void SetUp() override
	{
		CNhArtLoaderTest::SetUp();
		std::filesystem::create_directories(native(artRoot()));
#ifndef _WIN32
		boost::filesystem::permissions(artRoot(),boost::filesystem::owner_all);
#endif
	}
	static size_t countFiles(const boost::filesystem::path & folder)
	{
		size_t result=0;
		std::error_code error; // The folder may go away while it is counted.
		for(std::filesystem::recursive_directory_iterator at(native(folder),error),end;!error && at!=end;at.increment(error))
			result+=at->path().filename().string().starts_with("payload-");
		return result;
	}
	/// What an older version accepts: every cache under its final name is complete, and everything in the
	/// staging folder follows its own rule for clearing it. Returns whether the finished cache is still there.
	bool olderVersionCanStart(size_t payloads) const
	{
		const bool present=exists(artRoot()/"v1"/finished);
		if(present)
		{
			EXPECT_EQ(countFiles(artRoot()/"v1"/finished),payloads);
		}
		if(exists(artRoot()/"v1.staging"))
			for(const auto & entry:std::filesystem::directory_iterator(native(artRoot()/"v1.staging")))
			{
				const auto name=entry.path().filename().string();
				EXPECT_EQ(name.size(),finished.size()+std::string(".stage-0000-0000-0000-0000").size()) << name;
				EXPECT_TRUE(name.starts_with(finished+".stage-")) << name;
			}
		return present;
	}
	static void removeOld(const boost::filesystem::path & root,std::chrono::milliseconds budget=std::chrono::seconds(60))
	{
		nhart::removeObsoleteArtCaches(root,budget);
	}
};

TEST_F(NhArtObsoleteCacheTest, LoadingThePackWritesNothing)
{
	boost::filesystem::remove(artRoot());
	CNhArtLoader loader("",write(makeArchive({{"image.png",{1}}}).data));
	EXPECT_EQ(readAll(*loader.load(ResourcePath("image.png"))),(Bytes{1}));
	EXPECT_TRUE(boost::filesystem::is_empty(cacheRoot()));
	removeOld(cacheRoot()); // Nothing to do is not an error and creates nothing.
	EXPECT_TRUE(boost::filesystem::is_empty(cacheRoot()));
}

TEST_F(NhArtObsoleteCacheTest, RemovesFinishedAndInterruptedCachesCompletely)
{
	putCache(artRoot()/"v1"/finished);
	putCache(artRoot()/"v1"/(std::string(64,'b')));
	putCache(artRoot()/"v1.staging"/(finished+".stage-dead-0000-0000-beef"),2);
	put(artRoot()/"v1.prepare.lock","");
	put(cacheRoot()/"VCMI_Client_log.txt","log");
	removeOld(cacheRoot());
	EXPECT_FALSE(exists(artRoot()));
	EXPECT_TRUE(exists(cacheRoot()/"VCMI_Client_log.txt"));
}

TEST_F(NhArtObsoleteCacheTest, RemovesExtractionsThatStoppedAnywhere)
{
	const auto staging=artRoot()/"v1.staging";
	put(staging/(finished+".stage-0000-0000-0000-0001")/"payload-0",R"({"format":1,"entr)"); // Cut short.
	put(staging/(finished+".stage-0000-0000-0000-0002")/"payload-7","art"); // No manifest.
	putCache(staging/(finished+".stage-0000-0000-0000-0003"));
	std::filesystem::remove(native(staging/(finished+".stage-0000-0000-0000-0003")/"payload-1")); // A gap.
	std::filesystem::create_directories(native(staging/(finished+".stage-0000-0000-0000-0004"))); // Nothing yet.

	const std::vector<boost::filesystem::path> kept
	{
		staging/(finished+".stage-0000-0000-0000-0005")/"payload-1.png",
		staging/(finished+".stage-0000-0000-0000-0006")/"payload-1"/"file.txt", // A folder with a payload's name.
		staging/(finished+".stage-0000")/"payload-0", // Not the exact stage name.
	};
	for(const auto & file:kept)
		put(file,"mine");
	put(kept[0].parent_path()/"payload-0","art");
	removeOld(cacheRoot());
	for(const auto & file:kept)
		EXPECT_TRUE(exists(file)) << file;
	EXPECT_TRUE(exists(kept[0].parent_path()/"payload-0"));
	EXPECT_EQ(std::distance(std::filesystem::directory_iterator(native(staging)),{}),3);
}

TEST_F(NhArtObsoleteCacheTest, KeepsEverythingItCannotProveToBeOurs)
{
	const auto v1=artRoot()/"v1";
	const std::vector<boost::filesystem::path> kept
	{
		v1/"my-pictures"/"payload-0", // Not a cache name.
		v1/(std::string(64,'b'))/"notes.txt", // No payloads.
		v1/(std::string(64,'c'))/"payload-0", // No manifest.
		v1/(std::string(64,'d'))/"payload-3", // One file more than its manifest lists.
		v1/(std::string(64,'e'))/"extra.png", // A foreign file beside a real cache.
		v1/(std::string(64,'f'))/"payload-2", // A gap in the numbering.
		artRoot()/"other"/"file.txt",
	};
	putCache(v1/(std::string(64,'d')),4);
	putCache(v1/(std::string(64,'e')));
	putCache(v1/(std::string(64,'f')),1);
	for(const auto & file:kept)
		put(file,"mine");
	putCache(v1/finished);
	removeOld(cacheRoot());
	for(const auto & file:kept)
		EXPECT_TRUE(exists(file)) << file;
	EXPECT_TRUE(exists(v1/(std::string(64,'e'))/"payload-1"));
	EXPECT_FALSE(exists(v1/finished));
}

TEST_F(NhArtObsoleteCacheTest, ContinuesAtTheNextStartWhenTheTimeIsUp)
{
	constexpr size_t payloads=3000;
	putCache(artRoot()/"v1"/finished,payloads,payloads);
	removeOld(cacheRoot(),std::chrono::milliseconds(0));
	EXPECT_TRUE(olderVersionCanStart(payloads));

	// Whatever moment the time runs out at, an older version never finds a part of the cache.
	int starts=0;
	while(exists(artRoot()) && starts<10000)
	{
		removeOld(cacheRoot(),std::chrono::milliseconds(++starts));
		olderVersionCanStart(payloads);
	}
	EXPECT_FALSE(exists(artRoot()));
}

TEST_F(NhArtObsoleteCacheTest, TimeRunningOutHalfwayLeavesOnlyAStage)
{
	const auto stage=artRoot()/"v1.staging"/(finished+".stage-dead-0000-0000-beef");
	putCache(stage,2);
	putCache(artRoot()/"v1"/finished);
	std::filesystem::remove(native(stage/"payload-0")); // Where an interrupted removal can stop.
	EXPECT_TRUE(olderVersionCanStart(3));
	removeOld(cacheRoot());
	EXPECT_FALSE(exists(artRoot()));
}

#ifndef _WIN32
TEST_F(NhArtObsoleteCacheTest, KilledRemovalNeverLeavesAPartialCache)
{
	constexpr size_t payloads=8000;
	bool halfway=false;
	for(int attempt=0;attempt<20 && !halfway;++attempt)
	{
		putCache(artRoot()/"v1"/finished,payloads,payloads);
		const auto child=::fork();
		ASSERT_GE(child,0);
		if(child==0)
		{
			removeOld(cacheRoot());
			::_exit(0);
		}
		// Kill as soon as files begin to disappear.
		int status=0;
		while(countFiles(artRoot())>=payloads && ::waitpid(child,&status,WNOHANG)==0)
			;
		::kill(child,SIGKILL);
		::waitpid(child,&status,0);

		const bool present=olderVersionCanStart(payloads);
		const auto left=countFiles(artRoot());
		halfway=!present && left>0 && left<payloads;
		removeOld(cacheRoot());
		EXPECT_FALSE(exists(artRoot()));
		boost::filesystem::create_directories(artRoot());
		boost::filesystem::permissions(artRoot(),boost::filesystem::owner_all);
	}
	EXPECT_TRUE(halfway) << "No attempt was killed between the first and the last file";
}
#endif

TEST_F(NhArtObsoleteCacheTest, RemovesCachesBelowDeepPaths)
{
	auto deepRoot=cacheRoot();
	while(deepRoot.native().size()<260)
		deepRoot/="deep-cache-xxxxxxxxxxxxxxxx";
	const auto deepArt=deepRoot/"new-horizons-art";
	putCache(deepArt/"v1"/finished);
#ifndef _WIN32
	boost::filesystem::permissions(deepArt,boost::filesystem::owner_all);
#endif
	removeOld(deepRoot);
	EXPECT_FALSE(exists(deepArt));
	EXPECT_TRUE(exists(deepRoot));
	std::filesystem::remove_all(native(cacheRoot())); // TearDown uses ordinary paths.
}

TEST_F(NhArtObsoleteCacheTest, NeverFollowsLinksOutOfTheCache)
{
	// A junction on Windows: unlike a symbolic link, any user may create one.
	const auto link=[](boost::filesystem::path target,boost::filesystem::path at)
	{
#ifdef _WIN32
		const auto command="mklink /J \""+at.make_preferred().string()+"\" \""+target.make_preferred().string()+"\" >NUL";
		ASSERT_EQ(std::system(command.c_str()),0) << command;
#else
		boost::filesystem::create_directory_symlink(target,at);
#endif
	};
	const auto isLink=[](const boost::filesystem::path & path)
	{
#ifdef _WIN32
		const auto attributes=GetFileAttributesW(path.c_str());
		return attributes!=INVALID_FILE_ATTRIBUTES && (attributes&FILE_ATTRIBUTE_REPARSE_POINT)!=0;
#else
		return boost::filesystem::is_symlink(path);
#endif
	};
	const auto unlink=[](const boost::filesystem::path & path)
	{
#ifdef _WIN32
		ASSERT_TRUE(RemoveDirectoryW(path.c_str()));
#else
		ASSERT_TRUE(boost::filesystem::remove(path));
#endif
	};
	const auto stageName=finished+".stage-dead-0000-0000-beef";
	const auto outside=cacheRoot().parent_path()/"outside";
	putCache(outside/"v1"/finished);
	putCache(outside/"v1.staging"/stageName);
	const auto untouched=[&]()
	{
		return countFiles(outside/"v1"/finished)==3 && countFiles(outside/"v1.staging"/stageName)==3;
	};

	// One cache, one folder of caches, and the whole art folder as links.
	for(const auto & linked:{boost::filesystem::path("v1")/finished,boost::filesystem::path("v1.staging")/stageName,
		boost::filesystem::path("v1"),boost::filesystem::path("v1.staging")})
	{
		boost::filesystem::create_directories((artRoot()/linked).parent_path());
		link(outside/linked,artRoot()/linked);
		removeOld(cacheRoot());
		EXPECT_TRUE(untouched()) << linked;
		ASSERT_TRUE(isLink(artRoot()/linked)) << linked;
		unlink(artRoot()/linked);
		removeOld(cacheRoot()); // Tidies the empty folders.
		EXPECT_FALSE(exists(artRoot())) << linked;
		boost::filesystem::create_directory(artRoot());
#ifndef _WIN32
		boost::filesystem::permissions(artRoot(),boost::filesystem::owner_all);
#endif
	}
	boost::filesystem::remove(artRoot());
	link(outside,artRoot());
	removeOld(cacheRoot());
	EXPECT_TRUE(untouched());
	ASSERT_TRUE(isLink(artRoot()));
	unlink(artRoot());
}
}

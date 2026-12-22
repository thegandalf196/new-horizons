/*
 * main.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#include "StdInc.h"
#include "CVcmiTestConfig.h"
#include "ProfileIsolation.h"
#include "../lib/GameConstants.h"
#include "../lib/filesystem/CMemoryBuffer.h"
#include "../lib/logging/CBasicLogConfigurator.h"
#include "../lib/VCMIDirs.h"

int main(int argc, char * argv[])
{
	if(argc > 1 && std::string(argv[1]) == "--version")
	{
		std::cout << GameConstants::VCMI_VERSION << '\n';
		return 0;
	}
	bool help = false;
	for(int index = 1; index < argc; ++index)
	{
		const std::string argument(argv[index]);
		help = help || argument == "--help" || argument == "-h" || argument == "-?" || argument == "/?";
	}
	::testing::InitGoogleTest(&argc, argv);
	// Neither needs the engine, so neither may touch a profile.
	if(help || ::testing::GTEST_FLAG(list_tests))
		return RUN_ALL_TESTS();
	if(const auto refusal = profileIsolation::refusal())
	{
		std::cerr << "Tests not run. " << *refusal << '\n';
		return 2;
	}
	// Keep native content/schema diagnostics in the test profile instead of
	// silently running fixtures after a mod failed validation during bootstrap.
	CBasicLogConfigurator logging(VCMIDirs::get().userLogsPath() / "VCMI_Test_log.txt", nullptr);
	logging.configureDefault();
	::testing::AddGlobalTestEnvironment(new CVcmiTestConfig());
	return RUN_ALL_TESTS();
}

/*
 * EntryPoint.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

// EntryPoint.cpp : Defines the entry point for the console application.

#include "StdInc.h"
#include "../Global.h"
#include "PrivateWineStartupWitness.h"
#include "BugReportBootstrap.h"
#include "ClientStartup.h"
#include "ClientIntegrationDriver.h"
#include <vstd/DateUtils.h>

#include "../client/ClientCommandManager.h"
#include "../client/CMT.h"
#include "../client/CPlayerInterface.h"
#include "../client/CServerHandler.h"
#include "../client/GameEngine.h"
#include "../client/GameInstance.h"
#include "../client/gui/CursorHandler.h"
#include "../client/gui/WindowHandler.h"
#include "../client/mainmenu/CMainMenu.h"
#include "render/Graphics.h"
#include "render/IRenderHandler.h"
#include "../client/windows/CMessage.h"
#include "../client/windows/InfoWindows.h"

#include "../lib/AsyncRunner.h"
#include "../lib/CConsoleHandler.h"
#include "../lib/CConfigHandler.h"
#include "../lib/callback/BattleAISelection.h"
#include "../lib/CThreadHelper.h"
#include "../lib/ExceptionsCommon.h"
#include "../lib/filesystem/Filesystem.h"
#include "../lib/filesystem/NhArtObsoleteCache.h"
#include "../lib/logging/CBasicLogConfigurator.h"
#include "../lib/modding/IdentifierStorage.h"
#include "../lib/modding/CModHandler.h"
#include "../lib/modding/ModDescription.h"
#include "../lib/texts/CGeneralTextHandler.h"
#include "../lib/texts/MetaString.h"
#include "../lib/GameLibrary.h"
#include "../lib/ScopeGuard.h"
#include "../lib/VCMIDirs.h"

#include <boost/program_options.hpp>
#include <vstd/StringUtils.h>

#ifdef VCMI_SDL3
// SDL_main.h is header-only in SDL3 and emits the platform entry point here.
// When VCMI supplies its own wmain() below, SDL must not generate one.
#if defined(VCMI_WINDOWS) && !defined(__GNUC__) && defined(VCMI_WITH_DEBUG_CONSOLE)
#define SDL_MAIN_HANDLED
#endif
// iOS enters through client_main() in ios/main.m instead, so only the declaration of
// SDL_main() is wanted here - the generated entry point would collide with it
#ifdef VCMI_IOS
#define SDL_MAIN_NOIMPL
#endif
#include <SDL3/SDL_main.h>
#include <SDL3/SDL.h>
#else
#include <SDL_main.h>
#include <SDL.h>
#endif

#ifdef VCMI_ANDROID
#include "../lib/CAndroidVMHelper.h"
#ifdef VCMI_SDL3
#include <SDL3/SDL_system.h>
#else
#include <SDL_system.h>
#endif
#endif

#if __MINGW32__ && !defined(VCMI_SDL3)
#undef main
#endif

namespace po = boost::program_options;
namespace po_style = boost::program_options::command_line_style;

static std::optional<std::string> criticalInitializationError;

static void init()
{
	try
	{
		CStopWatch tmh;
		LIBRARY->initializeLibrary();
		logGlobal->info("Initializing VCMI_Lib: %d ms", tmh.getDiff());
	}
	catch (const DataLoadingException & e)
	{
		criticalInitializationError = e.what();
		return;
	}

	// Debug code to load all maps on start
	//ClientCommandManager commandController;
	//commandController.processCommand("translate maps", false);
}

static void checkForModLoadingFailure()
{
	const auto & brokenMods = LIBRARY->identifiersHandler->getModsWithFailedRequests();
	if (!brokenMods.empty())
	{
		MetaString messageText;
		messageText.appendTextID("vcmi.client.errors.modLoadingFailure");

		for (const auto & modID : brokenMods)
		{
			messageText.appendRawString(LIBRARY->modh->getModInfo(modID).getName());
			messageText.appendEOL();
		}
		CInfoWindow::showInfoDialog(messageText.toString(&GAME->translator()), {});
	}
}

static void prog_version()
{
	printf("%s\n", GameConstants::VCMI_VERSION);
	std::cout << VCMIDirs::get().genHelpString();
}

static void prog_help(const po::options_description &opts)
{
	auto time = std::time(nullptr);
	std::tm tm = vstd::safeLocalTime(time);
	printf("New Horizons - powered by %s\n", GameConstants::VCMI_PROJECT_NAME_VERSIONED);
	printf("Copyright (C) 2007-%d VCMI dev team - see AUTHORS file\n", tm.tm_year + 1900);
	printf("This is free software; see the source for copying conditions. There is NO\n");
	printf("warranty; not even for MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.\n");
	printf("\n");
	std::cout << opts;
}

#if defined(VCMI_WINDOWS) && !defined(__GNUC__) && defined(VCMI_WITH_DEBUG_CONSOLE)
int wmain(int argc, wchar_t* argv[])
#elif defined(VCMI_MOBILE)
int SDL_main(int argc, char *argv[])
#else
int main(int argc, char * argv[])
#endif
{
#ifdef VCMI_WINDOWS
	if(const int result = privateWineStartup::verifyBeforeSDL(); result != 0)
		return result;
#endif
#ifdef SDL_MAIN_HANDLED
	// entry point is provided by VCMI, so SDL has to be told that it already ran
	SDL_SetMainReady();
#endif

#ifdef VCMI_ANDROID
#ifdef VCMI_SDL3
	CAndroidVMHelper::initClassloader(SDL_GetAndroidJNIEnv());
#else
	CAndroidVMHelper::initClassloader(SDL_AndroidGetJNIEnv());
#endif
	// boost will crash without this
	setenv("LANG", "C", 1);
#endif

#if !defined(VCMI_MOBILE)
	// Correct working dir executable folder (not bundle folder) so we can use executable relative paths
	boost::filesystem::current_path(boost::filesystem::system_complete(argv[0]).parent_path());
#endif
	std::cout << "Starting... " << std::endl;
	po::options_description opts("Allowed options");
	po::variables_map vm;
#if defined(NH_CURE_CLIENT_INTEGRATION) || defined(NH_OWNED_PREPARATION_INTEGRATION)
	std::unique_ptr<ClientIntegrationDriver> clientIntegration;
#endif

	BugReportBootstrap::addOptions(opts);
	opts.add_options()
		("help,h", "display help and exit")
		("version,v", "display version information and exit")
		("testmap", po::value<std::string>(), "")
		("testsave", po::value<std::string>(), "")
		("leadership-mode", po::value<std::string>(), "New Horizons Leadership mode (no, soft or hard) requested for a --testmap game")
		("governors", po::value<std::string>(), "New Horizons Governors (on or off) requested for a --testmap game")
		("days-march", po::value<std::string>(), "New Horizons Day's March (on or off) requested for a --testmap game")
		("caravans", po::value<std::string>(), "New Horizons Caravans (on or off) requested for a --testmap game")
		("fog-of-war", po::value<std::string>(), "New Horizons Fog of War (on or off) requested for a --testmap game")
		("tournament", po::value<std::string>(), "New Horizons Tournament (best of 3, 5 or 7) requested for a --testmap game")
		("tournament-days", po::value<std::string>(), "days of the tournament fights, for example 14,28,42")
		("tournament-return", po::value<std::string>(), "whether tournament heroes beaten by neutral troops return to a town (on or off)")
		("computer-play", po::value<std::string>(), "How the computer plays (pawn, knight, rook, queen or king) requested for a --testmap game")
		("computer-starting-resources", po::value<std::string>(), "Starting resources of the computer players (the same five) requested for a --testmap game")
		("starting-resources", po::value<std::string>(), "Your starting resources (lavish, ample, fair, meagre or none) requested for a --testmap game")
		("spectate,s", "enable spectator interface for AI-only games")
		("spectate-ignore-hero", "wont follow heroes on adventure map")
		("spectate-hero-speed", po::value<int>(), "hero movement speed on adventure map")
		("spectate-battle-speed", po::value<int>(), "battle animation speed for spectator")
		("spectate-skip-battle", "skip battles in spectator view")
		("spectate-skip-battle-result", "skip battle result window")
		("onlyAI", "allow one to run without human player, all players will be default AI")
		("headless", "runs without GUI, implies --onlyAI")
		("ai", po::value<std::vector<std::string>>()->composing(), "Headless adventure controllers in player color order, starting with red. Repeat for additional colors.")
		("battle-ai", po::value<std::vector<std::string>>()->composing(), "Headless battle controllers in player color order, starting with red. Repeat for additional colors.")
		("neutral-battle-ai", po::value<std::string>(), "Headless battle controller for the neutral side")
		("oneGoodAI", "puts one default AI and the rest will be EmptyAI")
		("autoSkip", "automatically skip turns in GUI")
		("disable-video", "disable video player")
		("nointro,i", "skips intro movies")
		("donotstartserver,d","do not attempt to start server and just connect to it instead server")
		("serverport", po::value<si64>(), "override port specified in config file")
		("savefrequency", po::value<si64>(), "limit auto save creation to each N days");

	if(argc > 1)
	{
		try
		{
			po::store(po::parse_command_line(argc, argv, opts, po_style::unix_style|po_style::case_insensitive), vm);
		}
		catch(boost::program_options::error &e)
		{
			std::cerr << "Failure during parsing command-line options:\n" << e.what() << std::endl;
		}
	}

	po::notify(vm);
	if(vm.count("help"))
	{
		prog_help(opts);
#ifdef VCMI_IOS
		exit(0);
#else
		return 0;
#endif
	}
	if(vm.count("version"))
	{
		prog_version();
#ifdef VCMI_IOS
		exit(0);
#else
		return 0;
#endif
	}

	// Init old logging system and new (temporary) logging system
	CStopWatch total;
	CStopWatch pomtime;
	std::cout.flags(std::ios::unitbuf);

	setThreadNameLoggingOnly("MainGUI");
	BugReportBootstrap reports(vm);
	const auto & logPath = reports.logPath();

	reports.configureDefault();
	if(reports.isReporter())
		return reports.runReporter();
	logGlobal->info("Starting New Horizons client (VCMI %s engine); the product version is logged once the file system is ready", GameConstants::VCMI_VERSION);
	logGlobal->info("Creating console and configuring logger: %d ms", pomtime.getDiff());
	logGlobal->info("The log file will be saved to %s", logPath);

	// Init filesystem and settings
	try
	{
		LIBRARY = new GameLibrary;
		LIBRARY->initializeFilesystem(false);
		reports.captureProductIdentity();
		clientStartup::requireArtPackage();
		nhart::removeObsoleteArtCaches(VCMIDirs::get().userCachePath(), std::chrono::seconds(2));
	}
	catch (const DataLoadingException & e)
	{
		// Damaged or missing files are not a crash: explain them and leave.
		try
		{
			handleFatalError(e.what(), false);
		}
		catch (const GameShutdownException &)
		{
			reports.finishCleanly();
			return 1;
		}
	}

	Settings session = settings.write["session"];
	auto setSettingBool = [&](const std::string & key, const std::string & arg) {
		Settings s = settings.write(vstd::split(key, "/"));
		if(vm.count(arg))
			s->Bool() = true;
		else if(s->isNull())
			s->Bool() = false;
	};
	auto setSettingInteger = [&](const std::string & key, const std::string & arg, si64 defaultValue) {
		Settings s = settings.write(vstd::split(key, "/"));
		if(vm.count(arg))
			s->Integer() = vm[arg].as<si64>();
		else if(s->isNull())
			s->Integer() = defaultValue;
	};

	setSettingBool("session/onlyai", "onlyAI");
	setSettingBool("session/disableVideo", "disable-video");
	// Controllers other than New Horizons come only from this headless command line.
	battleAISelection::CommandLineControllers controllers;
	if(vm.count("headless") && vm.count("ai"))
		controllers.adventure = vm["ai"].as<std::vector<std::string>>();
	if(vm.count("headless") && vm.count("battle-ai"))
		controllers.battle = vm["battle-ai"].as<std::vector<std::string>>();
	if(vm.count("headless") && vm.count("neutral-battle-ai"))
		controllers.neutralBattle = vm["neutral-battle-ai"].as<std::string>();
	if(const auto rejected = battleAISelection::setCommandLineControllers(*session.operator->(), controllers))
	{
		std::cerr << *rejected << std::endl;
		return EXIT_FAILURE;
	}
	if(vm.count("headless"))
	{
		session["headless"].Bool() = true;
		session["onlyai"].Bool() = true;
	}
	else if(vm.count("spectate"))
	{
		session["spectate"].Bool() = true;
		session["spectate-ignore-hero"].Bool() = vm.count("spectate-ignore-hero");
		session["spectate-skip-battle"].Bool() = vm.count("spectate-skip-battle");
		session["spectate-skip-battle-result"].Bool() = vm.count("spectate-skip-battle-result");
		if(vm.count("spectate-hero-speed"))
			session["spectate-hero-speed"].Integer() = vm["spectate-hero-speed"].as<int>();
		if(vm.count("spectate-battle-speed"))
			session["spectate-battle-speed"].Float() = vm["spectate-battle-speed"].as<int>();
	}
	// Server settings
	setSettingBool("session/donotstartserver", "donotstartserver");

	// Init special testing settings
	setSettingInteger("session/serverport", "serverport", 0);
	setSettingInteger("general/saveFrequency", "savefrequency", 1);

	// Initialize logging based on settings
	reports.configure();
	logGlobal->debug("settings = %s", settings.toJsonNode().toString());

	try
	{
		clientStartup::verifyGameResources();

		if(!settings["session"]["headless"].Bool())
		{
			if(LIBRARY->getGameDataMode() == GameLibrary::GameDataMode::ROE)
				handleFatalError("Heroes III: Restoration of Erathia (including HD Edition) data files are not supported!", false);

			ENGINE = std::make_unique<GameEngine>();
		}

		GAME = std::make_unique<GameInstance>();

		if (ENGINE)
			ENGINE->setEngineUser(GAME.get());
#if defined(NH_CURE_CLIENT_INTEGRATION) || defined(NH_OWNED_PREPARATION_INTEGRATION)
		if(!ENGINE)
			throw std::runtime_error("Client integration requires the ordinary graphical bootstrap");
		clientIntegration = std::make_unique<ClientIntegrationDriver>(*GAME);
		ENGINE->setEngineUser(clientIntegration.get());
#endif
	
#ifndef VCMI_NO_THREADED_LOAD
		//we can properly play intro only in the main thread, so we have to move loading to the separate thread
		std::thread loading([]()
		{
			setThreadName("initialize");
			init();
		});
#else
		init();
#endif

#ifndef VCMI_NO_THREADED_LOAD
	#ifdef VCMI_ANDROID // android loads the data quite slowly so we display native progressbar to prevent having only black screen for few seconds
		{
			CAndroidVMHelper vmHelper;
			vmHelper.callStaticVoidMethod(CAndroidVMHelper::NATIVE_METHODS_DEFAULT_CLASS, "showProgress");
	#endif // ANDROID
			loading.join();
	#ifdef VCMI_ANDROID
			vmHelper.callStaticVoidMethod(CAndroidVMHelper::NATIVE_METHODS_DEFAULT_CLASS, "hideProgress");
		}
	#endif // ANDROID
#endif // THREADED

		if (criticalInitializationError.has_value())
		{
			handleFatalError(criticalInitializationError.value(), false);
		}

		if (ENGINE)
		{
			pomtime.getDiff();
			graphics = new Graphics(); // should be before curh
			ENGINE->renderHandler().onLibraryLoadingFinished(LIBRARY);

			CMessage::init();
			logGlobal->info("Message handler: %d ms", pomtime.getDiff());

			ENGINE->cursor().init();
			ENGINE->cursor().show();
		}

		logGlobal->info("Initialization of VCMI (together): %d ms", total.getDiff());

		session["autoSkip"].Bool()  = vm.count("autoSkip");
		session["oneGoodAI"].Bool() = vm.count("oneGoodAI");
		session["aiSolo"].Bool() = false;
	
		const std::pair<const char *, const char *> nhOptionFlags[] = {{"leadership-mode", "leadershipMode"},
			{"governors", "governors"}, {"days-march", "daysMarch"}, {"caravans", "caravans"}, {"fog-of-war", "fogOfWar"},
			{"tournament", "tournament"}, {"tournament-days", "tournamentDays"},
			{"computer-play", "computerPlay"}, {"starting-resources", "startingResources"},
			{"computer-starting-resources", "computerStartingResources"},
			{"tournament-return", "tournamentReturn"}};
		for(const auto & option : nhOptionFlags)
			if(vm.count(option.first))
				session[option.second].String() = vm[option.first].as<std::string>();
		if(vm.count("testmap"))
		{
			session["testmap"].String() = vm["testmap"].as<std::string>();
			session["onlyai"].Bool() = true;
			GAME->server().debugStartTest(session["testmap"].String(), false);
		}
		else if(vm.count("testsave"))
		{
			session["testsave"].String() = vm["testsave"].as<std::string>();
			session["onlyai"].Bool() = true;
			GAME->server().debugStartTest(session["testsave"].String(), true);
		}
		else if (!settings["session"]["headless"].Bool())
		{
			GAME->mainmenu()->makeActiveInterface();

			bool playIntroVideo = !vm.count("battle") && !vm.count("nointro") && settings["video"]["showIntro"].Bool();
			if(playIntroVideo)
				GAME->mainmenu()->playIntroVideos();
			else
				GAME->mainmenu()->playMusic();
			clientStartup::notifyLauncherReady();
		}
	
#ifndef VCMI_UNIX
		// on Linux, name of main thread is also name of our process. Which we don't want to change
		setThreadName("MainGUI");
#endif

		const auto & runMainLoop = []()
		{
			try
			{
				if (ENGINE)
				{
					checkForModLoadingFailure();
					ENGINE->mainLoop();
				}
				else
				{
					GAME->server().waitForNetworkThread();
				}
			}
			catch (const GameShutdownException & )
			{
				// no-op - just break out of main loop
				logGlobal->info("Main loop termination requested");
			}
		};

		const auto & cleanupEngine = [&reports
#if defined(NH_CURE_CLIENT_INTEGRATION) || defined(NH_OWNED_PREPARATION_INTEGRATION)
			, &clientIntegration
#endif
		]()
		{
			if(settings["session"]["headless"].Bool() && GAME->server().client)
				GAME->server().endGameplay();

			{
				// Both teardown paths temporarily unlock interfaceMutex while waiting.
				// Keep ownership until gameplay and its windows have been removed.
				std::unique_lock<std::mutex> interfaceLock;
				if(ENGINE)
					interfaceLock = std::unique_lock<std::mutex>(ENGINE->interfaceMutex);

				if(ENGINE)
				{
#if defined(NH_CURE_CLIENT_INTEGRATION) || defined(NH_OWNED_PREPARATION_INTEGRATION)
					clientIntegration->detach();
#endif
					GAME->server().endNetwork();
				}
				else
				{
					GAME->server().endNetwork();
				}

				if(!settings["session"]["headless"].Bool())
				{
					if(GAME->server().client)
						GAME->server().endGameplay();

					if (ENGINE)
						ENGINE->windows().clear();
				}
			}

			GAME.reset();

			if(!settings["session"]["headless"].Bool())
			{
				CMessage::dispose();
				delete graphics;
				graphics = nullptr;
			}

			if(ENGINE)
			{
				// must be executed before reset - since unique_ptr resets pointer to null before calling destructor
				ENGINE->async().wait();

				ENGINE.reset();
			}

			delete LIBRARY;
			LIBRARY = nullptr;
			reports.deconfigure();

			std::cout << "Ending...\n";
		};

		auto onExit = vstd::makeScopeGuard(cleanupEngine);
		runMainLoop();
	}
	catch (const GameShutdownException &)
	{
		logGlobal->info("Shutdown requested during initialization");
	}
	reports.finishCleanly();
#if defined(NH_CURE_CLIENT_INTEGRATION) || defined(NH_OWNED_PREPARATION_INTEGRATION)
	return clientIntegration ? clientIntegration->result() : 1;
#else
	return 0;
#endif
}

/// Notify user about encountered fatal error and terminate the game
/// TODO: decide on better location for this method
void handleFatalError(const std::string & message, bool terminate)
{
	logGlobal->error("FATAL ERROR ENCOUNTERED, VCMI WILL NOW TERMINATE");
	logGlobal->error("Reason: %s", message);

	std::string messageToShow = "Fatal error! " + message;

	SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Fatal error!", messageToShow.c_str(), nullptr);

	if (terminate)
		throw std::runtime_error(message);
	else
		throw GameShutdownException();
}

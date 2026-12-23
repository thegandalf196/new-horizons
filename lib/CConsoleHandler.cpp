/*
 * CConsoleHandler.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CConsoleHandler.h"
#include "CConfigHandler.h"

#include "CrashLocation.h"
#include "CThreadHelper.h"
#include "VCMIDirs.h"
#include <boost/stacktrace.hpp>
#include <cstdio>

#if defined(NDEBUG) && !defined(VCMI_ANDROID)
#define USE_ON_TERMINATE
#endif

#if defined(NDEBUG) && defined(VCMI_WINDOWS)
#define USE_UNHANDLED_EXCEPTION_FILTER
#define CREATE_MEMORY_DUMP
#endif

// The crash record needs glibc's backtrace. A sanitizer build keeps its own report.
#if defined(NDEBUG) && defined(__linux__) && defined(__GLIBC__) && !defined(VCMI_ANDROID) \
	&& !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_THREAD__)
#define USE_FATAL_SIGNAL_REPORT
#include <csignal>
#include <execinfo.h>
#include <ucontext.h>
#include <unistd.h>
#endif

#ifndef VCMI_WINDOWS
constexpr const char * CONSOLE_GREEN = "\x1b[1;32m";
constexpr const char * CONSOLE_RED = "\x1b[1;31m";
constexpr const char * CONSOLE_MAGENTA = "\x1b[1;35m";
constexpr const char * CONSOLE_YELLOW = "\x1b[1;33m";
constexpr const char * CONSOLE_WHITE = "\x1b[1;37m";
constexpr const char * CONSOLE_GRAY = "\x1b[1;30m";
constexpr const char * CONSOLE_TEAL = "\x1b[1;36m";
#else
#include <windows.h>
#include <dbghelp.h>
#ifndef __MINGW32__
	#pragma comment(lib, "dbghelp.lib")
#endif
HANDLE handleIn;
HANDLE handleOut;
HANDLE handleErr;
constexpr int32_t CONSOLE_GREEN = FOREGROUND_GREEN | FOREGROUND_INTENSITY;
constexpr int32_t CONSOLE_RED = FOREGROUND_RED | FOREGROUND_INTENSITY;
constexpr int32_t CONSOLE_MAGENTA = FOREGROUND_RED | FOREGROUND_BLUE | FOREGROUND_INTENSITY;
constexpr int32_t CONSOLE_YELLOW = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY;
constexpr int32_t CONSOLE_WHITE = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY;
constexpr int32_t CONSOLE_GRAY = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;
constexpr int32_t CONSOLE_TEAL = FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY;
#endif

#ifdef CREATE_MEMORY_DUMP

static void createMemoryDump(MINIDUMP_EXCEPTION_INFORMATION * meinfo)
{
	//create file where dump will be placed
	std::array<wchar_t, MAX_PATH + 1> executablePath{};
	GetModuleFileNameW(nullptr, executablePath.data(), MAX_PATH);
	const auto dumpName = boost::filesystem::path(executablePath.data()).filename().wstring() + L"_crashinfo.dmp";
	const auto dumpPath = VCMIDirs::get().userLogsPath() / dumpName;
	HANDLE dfile = CreateFileW(dumpPath.c_str(), GENERIC_READ|GENERIC_WRITE, FILE_SHARE_WRITE|FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
	logGlobal->error("Crash info will be put in %s", dumpPath.string());
	
	auto dumpType = MiniDumpWithDataSegs;

	if(settings["general"]["extraDump"].Bool())
	{
		dumpType = (MINIDUMP_TYPE)(
			MiniDumpWithFullMemory
			| MiniDumpWithFullMemoryInfo
			| MiniDumpWithHandleData
			| MiniDumpWithUnloadedModules
			| MiniDumpWithThreadInfo);
	}

	MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), dfile, dumpType, meinfo, nullptr, nullptr);
	MessageBoxA(0, "VCMI has crashed. We are sorry. File with information about encountered problem has been created.", "VCMI Crashhandler", MB_OK | MB_ICONERROR);
}

#endif

#ifdef USE_UNHANDLED_EXCEPTION_FILTER
const char* exceptionName(DWORD exc)
{
#define EXC_CASE(EXC)	case EXCEPTION_##EXC : return "EXCEPTION_" #EXC
	switch (exc)
	{
		EXC_CASE(ACCESS_VIOLATION);
		EXC_CASE(DATATYPE_MISALIGNMENT);
		EXC_CASE(BREAKPOINT);
		EXC_CASE(SINGLE_STEP);
		EXC_CASE(ARRAY_BOUNDS_EXCEEDED);
		EXC_CASE(FLT_DENORMAL_OPERAND);
		EXC_CASE(FLT_DIVIDE_BY_ZERO);
		EXC_CASE(FLT_INEXACT_RESULT);
		EXC_CASE(FLT_INVALID_OPERATION);
		EXC_CASE(FLT_OVERFLOW);
		EXC_CASE(FLT_STACK_CHECK);
		EXC_CASE(FLT_UNDERFLOW);
		EXC_CASE(INT_DIVIDE_BY_ZERO);
		EXC_CASE(INT_OVERFLOW);
		EXC_CASE(PRIV_INSTRUCTION);
		EXC_CASE(IN_PAGE_ERROR);
		EXC_CASE(ILLEGAL_INSTRUCTION);
		EXC_CASE(NONCONTINUABLE_EXCEPTION);
		EXC_CASE(STACK_OVERFLOW);
		EXC_CASE(INVALID_DISPOSITION);
		EXC_CASE(GUARD_PAGE);
		EXC_CASE(INVALID_HANDLE);
	default:
		return "UNKNOWN EXCEPTION";
	}
#undef EXC_CASE
}

/// Return addresses of the faulting thread, innermost first, read from the
/// exception's register context with the system unwinder. No symbols, no
/// dbghelp. Kept free of C++ objects so the guard below can cover it: a
/// corrupted stack must end the walk, not the handler.
static std::size_t walkFaultingStack(const CONTEXT * start, const void ** frames, std::size_t capacity)
{
	std::size_t count = 0;
#if defined(_M_X64)
#ifdef _MSC_VER
	__try
	{
#endif
		CONTEXT context = *start;
		while(count < capacity)
		{
			frames[count++] = reinterpret_cast<const void *>(context.Rip);
			DWORD64 imageBase = 0;
			PRUNTIME_FUNCTION function = context.Rip ? RtlLookupFunctionEntry(context.Rip, &imageBase, nullptr) : nullptr;
			if(function)
			{
				PVOID handlerData = nullptr;
				DWORD64 establisherFrame = 0;
				RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, context.Rip, function, &context, &handlerData, &establisherFrame, nullptr);
			}
			else
			{
				// A leaf function, or a call through a bad pointer: the return address is on top.
				if(context.Rsp == 0 || count > 1)
					break;
				context.Rip = *reinterpret_cast<const DWORD64 *>(context.Rsp);
				context.Rsp += sizeof(DWORD64);
			}
			if(context.Rip == 0)
				break;
		}
#ifdef _MSC_VER
	}
	__except(EXCEPTION_EXECUTE_HANDLER)
	{
	}
#endif
#else
	(void)start;
	(void)frames;
	(void)capacity;
#endif
	return count;
}

LONG WINAPI onUnhandledException(EXCEPTION_POINTERS* exception)
{
	logGlobal->error("Disaster happened.");

	PEXCEPTION_RECORD einfo = exception->ExceptionRecord;

	// Static: an exception filter may run with very little stack left.
	static char summary[96];
	static char location[crashLocation::FRAME_TEXT];
	static char stackText[crashLocation::STACK_TEXT];
	static const void * frames[crashLocation::MAX_FRAMES];

	std::snprintf(summary, sizeof(summary), "%s (0x%08lX)", exceptionName(einfo->ExceptionCode), static_cast<unsigned long>(einfo->ExceptionCode));
	logGlobal->error("Crash: %s", static_cast<const char *>(summary));

	if (einfo->ExceptionCode == EXCEPTION_ACCESS_VIOLATION)
	{
		logGlobal->error("Attempt to %s 0x%8x", (einfo->ExceptionInformation[0] == 1 ? "write to" : "read from"), (void*)einfo->ExceptionInformation[1]);
	}

	crashLocation::describeAddress(einfo->ExceptionAddress, location, sizeof(location));
	logGlobal->error("Crash location: %s", static_cast<const char *>(location));

	const std::size_t frameCount = exception->ContextRecord ? walkFaultingStack(exception->ContextRecord, frames, crashLocation::MAX_FRAMES) : 0;
	if(frameCount != 0)
	{
		crashLocation::describeStack(frames, frameCount, stackText, sizeof(stackText));
		logGlobal->error("Crash stack: %s", static_cast<const char *>(stackText));
	}

	const DWORD threadId = ::GetCurrentThreadId();
	logGlobal->error("Thread ID: %d", threadId);

	//exception info to be placed in the dump
	MINIDUMP_EXCEPTION_INFORMATION meinfo = {threadId, exception, TRUE};

#ifdef CREATE_MEMORY_DUMP
	createMemoryDump(&meinfo);
#endif

	return EXCEPTION_EXECUTE_HANDLER;
}
#endif

#ifdef USE_FATAL_SIGNAL_REPORT
static volatile std::sig_atomic_t fatalSignalNumber = 0;

static const char * fatalSignalName(int number)
{
	switch(number)
	{
	case SIGSEGV: return "SIGSEGV";
	case SIGBUS: return "SIGBUS";
	case SIGILL: return "SIGILL";
	case SIGFPE: return "SIGFPE";
	case SIGABRT: return "SIGABRT";
	default: return "signal";
	}
}

/// The record below takes the logger's lock. If the fault happened while that
/// lock (or the allocator's) was held, writing can never finish: end the process
/// with the original signal instead of leaving a frozen window.
static void onFatalReportTimeout(int)
{
	const int number = fatalSignalNumber;
	::signal(number, SIG_DFL);
	::raise(number);
	::_exit(128 + number);
}

/// Records what the process was doing, then lets the signal end it as before, so
/// the exit status, the core dump and the launcher's classification do not change.
static void onFatalSignal(int number, siginfo_t * info, void * rawContext)
{
	// SA_RESETHAND restored the default action: a second fault in here ends the process.
	fatalSignalNumber = number;
	::signal(SIGALRM, onFatalReportTimeout);
	::alarm(3);

	static char location[crashLocation::FRAME_TEXT];
	static char stackText[crashLocation::STACK_TEXT];
	static void * frames[crashLocation::MAX_FRAMES + 2];

	logGlobal->error("Disaster happened.");
	const bool sentByProcess = info && info->si_code <= 0;
	if(sentByProcess)
		logGlobal->error("Crash: %s (signal %d), sent by a process", fatalSignalName(number), number);
	else
		logGlobal->error("Crash: %s (signal %d), address 0x%016x", fatalSignalName(number), number,
			static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(info ? info->si_addr : nullptr)));

	const void * faulting = nullptr;
#if defined(__x86_64__)
	if(rawContext)
		faulting = reinterpret_cast<const void *>(static_cast<const ucontext_t *>(rawContext)->uc_mcontext.gregs[REG_RIP]);
#elif defined(__aarch64__)
	if(rawContext)
		faulting = reinterpret_cast<const void *>(static_cast<const ucontext_t *>(rawContext)->uc_mcontext.pc);
#else
	(void)rawContext;
#endif
	if(faulting)
	{
		crashLocation::describeAddress(faulting, location, sizeof(location));
		logGlobal->error("Crash location: %s", static_cast<const char *>(location));
	}

	// The first two frames are this handler and the signal trampoline.
	const int captured = ::backtrace(frames, static_cast<int>(crashLocation::MAX_FRAMES + 2));
	if(captured > 2)
	{
		crashLocation::describeStack(const_cast<const void * const *>(frames + 2), static_cast<std::size_t>(captured - 2), stackText, sizeof(stackText));
		logGlobal->error("Crash stack: %s", static_cast<const char *>(stackText));
	}

	::alarm(0);
	::raise(number);
}

static void installFatalSignalReport()
{
	struct sigaction action = {};
	action.sa_sigaction = onFatalSignal;
	action.sa_flags = SA_SIGINFO | SA_RESETHAND | SA_NODEFER;
	sigemptyset(&action.sa_mask);
	for(const int number : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT})
		::sigaction(number, &action, nullptr);
}
#endif

#ifdef USE_ON_TERMINATE
[[noreturn]] static void onTerminate()
{
	logGlobal->error("Disaster happened.");
	try
	{
		std::exception_ptr eptr{std::current_exception()};
		if (eptr)
		{
			std::rethrow_exception(eptr);
		}
		else
		{
			logGlobal->error("...but no current exception found!");
		}
	}
	catch (const std::exception& exc)
	{
		logGlobal->error("Reason: %s", exc.what());
	}
	catch (...)
	{
		logGlobal->error("Reason: unknown exception!");
	}

	logGlobal->error("Call stack information:");
	std::stringstream stream;
	stream << boost::stacktrace::stacktrace();
	logGlobal->error("%s", stream.str());

#ifdef CREATE_MEMORY_DUMP
	const DWORD threadId = ::GetCurrentThreadId();
	logGlobal->error("Thread ID: %d", threadId);

	createMemoryDump(nullptr);
#endif
	std::abort();
}
#endif

void CConsoleHandler::setColor(EConsoleTextColor color)
{
	TColor colorCode;
	switch(color)
	{
	case EConsoleTextColor::DEFAULT:
		colorCode = defColor;
		break;
	case EConsoleTextColor::GREEN:
		colorCode = CONSOLE_GREEN;
		break;
	case EConsoleTextColor::RED:
		colorCode = CONSOLE_RED;
		break;
	case EConsoleTextColor::MAGENTA:
		colorCode = CONSOLE_MAGENTA;
		break;
	case EConsoleTextColor::YELLOW:
		colorCode = CONSOLE_YELLOW;
		break;
	case EConsoleTextColor::WHITE:
		colorCode = CONSOLE_WHITE;
		break;
	case EConsoleTextColor::GRAY:
		colorCode = CONSOLE_GRAY;
		break;
	case EConsoleTextColor::TEAL:
		colorCode = CONSOLE_TEAL;
		break;
	default:
		colorCode = defColor;
		break;
	}
#ifdef VCMI_WINDOWS
	SetConsoleTextAttribute(handleOut, colorCode);
	if (color == EConsoleTextColor::DEFAULT)
		colorCode = defErrColor;
	SetConsoleTextAttribute(handleErr, colorCode);
#else
	std::cout << colorCode;
#endif
}

int CConsoleHandler::run()
{
	setThreadName("consoleHandler");
	//disabling sync to make in_avail() work (othervice always returns 0)
	{
		std::lock_guard guard(smx);
		std::ios::sync_with_stdio(false);
	}
	std::string buffer;

	while ( std::cin.good() )
	{
#ifndef _MSC_VER
		//check if we have some unreaded symbols
		if (std::cin.rdbuf()->in_avail())
		{
			if ( getline(std::cin, buffer).good() )
				if ( cb )
					cb(buffer, false);
		}

		std::unique_lock guard(shutdownMutex);
		shutdownVariable.wait_for(guard, std::chrono::seconds(1));

		if (shutdownPending)
			return -1;
#else
		std::getline(std::cin, buffer);
		if ( cb )
			cb(buffer, false);
#endif
	}
	return -1;
}

CConsoleHandler::CConsoleHandler()
	:CConsoleHandler(std::function<void(const std::string &, bool)>{})
{}

CConsoleHandler::CConsoleHandler(const std::function<void(const std::string &, bool)> & callback)
	:cb(callback)
{
#ifdef VCMI_WINDOWS
	handleIn = GetStdHandle(STD_INPUT_HANDLE);
	handleOut = GetStdHandle(STD_OUTPUT_HANDLE);
	handleErr = GetStdHandle(STD_ERROR_HANDLE);

	CONSOLE_SCREEN_BUFFER_INFO csbi;
	GetConsoleScreenBufferInfo(handleOut,&csbi);
	defColor = csbi.wAttributes;

	GetConsoleScreenBufferInfo(handleErr, &csbi);
	defErrColor = csbi.wAttributes;
#else
	defColor = "\x1b[0m";
#endif

#ifdef USE_UNHANDLED_EXCEPTION_FILTER
	SetUnhandledExceptionFilter(onUnhandledException);
#endif

#ifdef USE_FATAL_SIGNAL_REPORT
	installFatalSignalReport();
#endif

#ifdef USE_ON_TERMINATE
	std::set_terminate(onTerminate);
#endif
}

CConsoleHandler::~CConsoleHandler()
{
	logGlobal->info("Killing console...");
	end();
	logGlobal->info("Killing console... done!");
}
void CConsoleHandler::end()
{
	if (thread.joinable())
	{
#ifndef _MSC_VER
		shutdownPending = true;
		shutdownVariable.notify_all();
#else
		TerminateThread(thread.native_handle(),0);
#endif
		thread.join();
	}
}

void CConsoleHandler::start()
{
	thread = std::thread(std::bind(&CConsoleHandler::run, this));
}

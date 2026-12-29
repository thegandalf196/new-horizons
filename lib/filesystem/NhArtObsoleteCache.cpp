/* Removal of the artwork caches that older versions extracted, GPL-2.0-or-later. */
#include "StdInc.h"
#include "NhArtObsoleteCache.h"
#include "NhArtNativePath.h"
#include "../ScopeGuard.h"
#include "../json/JsonParser.h"
#include <filesystem>
#include <optional>
#include <set>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
namespace nhart
{
	namespace
	{
		namespace fs = std::filesystem;
		void check(bool valid, const std::string & message = "Linked or inaccessible path in the old artwork cache")
		{
			if(!valid)
			throw std::runtime_error(message);
		}
		// Keep ancestor handles open throughout operations. POSIX traverses from / using
		// O_NOFOLLOW/openat; Windows rejects reparse points and denies rename/delete of
		// pinned directories. Never recursively remove directories on failure.
		class Directory
		{
		public:
			fs::path path;
#ifdef _WIN32
			std::vector<HANDLE> ancestors;
			explicit Directory(const fs::path & location) : path(detail::absoluteCachePath(location))
			{
				try
				{
					const auto components=detail::cachePathComponents(path);
					fs::path current=components.root;
					const auto pin=[&]()
					{
						const auto native=detail::nativeCachePath(current);
						const auto handle=CreateFileW(native.c_str(),FILE_READ_ATTRIBUTES,
						FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,
						FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
						check(handle!=INVALID_HANDLE_VALUE);
						ancestors.push_back(handle);
						BY_HANDLE_FILE_INFORMATION info
						{
						};
						check(GetFileInformationByHandle(handle,&info));
						check((info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) && !(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT));
					};
					pin();
					for(const auto & part : components.relative)
					{
						check(part!="." && part!="..");
						current/=part;
						pin();
					}
				}
				catch(...)
				{
					for(auto handle:ancestors)CloseHandle(handle);
					throw;
				}
			}
			~Directory()
			{
				for(auto it=ancestors.rbegin();it!=ancestors.rend();++it)CloseHandle(*it);
			}
#else
			int handle=-1;
			explicit Directory(const fs::path & location) : path(fs::absolute(location).lexically_normal())
			{
				handle=::open("/",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
				try
				{
					check(handle>=0);
					for(const auto & part:path.relative_path())
					{
						const auto name=part.string();
						check(name!="." && name!="..");
						const int next=::openat(handle,name.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
						check(next>=0);
						::close(handle);
						handle=next;
					}
				}
				catch(...)
				{
					if(handle>=0)::close(handle);
					throw;
				}
			}
			~Directory()
			{
				if(handle>=0)::close(handle);
			}
#endif
			Directory(const Directory &)=delete;
			Directory & operator=(const Directory &)=delete;
			void removeEmpty(const std::string & name)
			{
#ifdef _WIN32
				check(RemoveDirectoryW(detail::nativeCachePath(path/name).c_str()));
#else
				check(::unlinkat(handle,name.c_str(),AT_REMOVEDIR)==0);
#endif
			}
			/// Removes one directory entry by name. Never follows a link: a linked
			/// name is removed itself, never its target.
			void removeFile(const std::string & name)
			{
#ifdef _WIN32
				check(DeleteFileW(detail::nativeCachePath(path/name).c_str()));
#else
				check(::unlinkat(handle,name.c_str(),0)==0);
#endif
			}
		};
		/// Reads one regular file of the directory without following a link.
		std::vector<ui8> readFile(Directory & parent,const std::string & name,ui64 limit)
		{
			std::vector<ui8> bytes;
#ifdef _WIN32
			const auto handle=CreateFileW(detail::nativeCachePath(parent.path/name).c_str(),GENERIC_READ,
				FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
			check(handle!=INVALID_HANDLE_VALUE);
			const auto close=vstd::makeScopeGuard([&](){CloseHandle(handle);});
			BY_HANDLE_FILE_INFORMATION info
			{
			};
			check(GetFileInformationByHandle(handle,&info) && !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)));
			const auto size=(static_cast<ui64>(info.nFileSizeHigh)<<32)|info.nFileSizeLow;
			check(size<=limit);
			bytes.resize(static_cast<size_t>(size));
			for(size_t done=0;done<bytes.size();)
			{
				DWORD count=0;
				check(ReadFile(handle,bytes.data()+done,static_cast<DWORD>(bytes.size()-done),&count,nullptr) && count>0);
				done+=count;
			}
#else
			const int handle=::openat(parent.handle,name.c_str(),O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
			check(handle>=0);
			const auto close=vstd::makeScopeGuard([&](){::close(handle);});
			struct stat info
			{
			};
			check(::fstat(handle,&info)==0 && S_ISREG(info.st_mode) && static_cast<ui64>(info.st_size)<=limit);
			bytes.resize(static_cast<size_t>(info.st_size));
			for(size_t done=0;done<bytes.size();)
			{
				const auto count=::read(handle,bytes.data()+done,bytes.size()-done);
				if(count<0 && errno==EINTR)
					continue;
				check(count>0);
				done+=static_cast<size_t>(count);
			}
#endif
			return bytes;
		}
		/// Operating-system lock on a regular file: the kernel releases it when the
		/// owning process exits for any reason (crash, kill, Ctrl+C), so an
		/// older version that is preparing a cache is never disturbed.
		class PreparationLock
		{
#ifdef _WIN32
			HANDLE handle=INVALID_HANDLE_VALUE;
			bool tryAcquire(Directory & parent,const std::string & name)
			{
				// Exclusive share mode is the lock; delete-on-close removes the file
				// when the handle is closed, including by process termination.
				handle=CreateFileW(detail::nativeCachePath(parent.path/name).c_str(),GENERIC_READ|GENERIC_WRITE|DELETE,0,nullptr,OPEN_ALWAYS,
				FILE_ATTRIBUTE_NORMAL|FILE_FLAG_DELETE_ON_CLOSE|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
				if(handle==INVALID_HANDLE_VALUE)
				{
					const auto error=GetLastError();
					check(error==ERROR_SHARING_VIOLATION || error==ERROR_ACCESS_DENIED,"Cannot open the lock of the old artwork cache");
					return false;
				}
				BY_HANDLE_FILE_INFORMATION info
				{
				};
				check(GetFileInformationByHandle(handle,&info) && !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)));
				return true;
			}
#else
			int handle=-1;
			bool tryAcquire(Directory & parent,const std::string & name)
			{
				if(handle<0)
				{
					handle=::openat(parent.handle,name.c_str(),O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600);
					check(handle>=0,"Cannot open the lock of the old artwork cache");
					struct stat info
					{
					};
					check(::fstat(handle,&info)==0 && S_ISREG(info.st_mode) && info.st_nlink==1 && info.st_uid==::geteuid());
				}
				if(::flock(handle,LOCK_EX|LOCK_NB)==0)return true;
				check(errno==EWOULDBLOCK || errno==EINTR,"Cannot lock the old artwork cache");
				return false;
			}
#endif
		public:
			/// Refuses while an older version prepares a cache; the next start tries again.
			PreparationLock(Directory & parent,const std::string & name)
			{
				try
				{
					check(tryAcquire(parent,name),"an older version is preparing it");
				}
				catch(...)
				{
					close();
					throw;
				}
			}
			~PreparationLock()
			{
				close();
			}
		private:
			void close() noexcept
			{
#ifdef _WIN32
				if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);
#else
				if(handle>=0)::close(handle);
#endif
			}
			PreparationLock(const PreparationLock &)=delete;
			PreparationLock & operator=(const PreparationLock &)=delete;
		};
		constexpr size_t digestLength=64;
		constexpr std::string_view payloadPrefix="payload-";
		constexpr std::string_view stagePattern=".stage-%%%%-%%%%-%%%%-%%%%";

		bool isHex(char c)
		{
			return (c>='0' && c<='9') || (c>='a' && c<='f');
		}

		/// `<SHA-256 of a package>`: a finished cache.
		bool isCacheName(std::string_view name)
		{
			return name.size()==digestLength && std::all_of(name.begin(),name.end(),isHex);
		}

		/// `<SHA-256 of a package>.stage-...`: an extraction that has not finished.
		bool isStageName(std::string_view name)
		{
			if(name.size()<digestLength || !isCacheName(name.substr(0,digestLength)))
				return false;
			const auto suffix=name.substr(digestLength);
			return std::equal(suffix.begin(),suffix.end(),stagePattern.begin(),stagePattern.end(),
				[](char actual,char expected){return expected=='%' ? isHex(actual) : actual==expected;});
		}

		bool isPayloadName(std::string_view name)
		{
			return name.starts_with(payloadPrefix) && name.size()>payloadPrefix.size()
				&& std::all_of(name.begin()+payloadPrefix.size(),name.end(),[](char c){return c>='0' && c<='9';});
		}

		std::string payloadName(size_t index)
		{
			return std::string(payloadPrefix)+std::to_string(index);
		}

		std::vector<std::string> entryNames(const Directory & directory)
		{
			std::vector<std::string> result;
			for(const auto & entry:boost::filesystem::directory_iterator(boost::filesystem::path(detail::nativeCachePath(directory.path).native())))
				result.push_back(entry.path().filename().string());
			return result;
		}

		/// The files of an unfinished extraction, nothing when anything else is in it. An extraction can stop
		/// anywhere, even inside the manifest, so this is the rule by which older versions clear it themselves:
		/// its strict name, and only regular files named payload-<number>.
		std::optional<std::vector<std::string>> stagePayloads(const Directory & stage)
		{
			std::vector<std::string> result;
			for(const auto & entry:boost::filesystem::directory_iterator(boost::filesystem::path(detail::nativeCachePath(stage.path).native())))
			{
				result.push_back(entry.path().filename().string());
				if(!isPayloadName(result.back()) || !boost::filesystem::is_regular_file(entry.symlink_status()))
					return std::nullopt;
			}
			return result;
		}

		/// The files of a finished cache when the directory provably is one, nothing otherwise.
		/// The proof: it holds only payload-0 ... payload-N without a gap, and payload-0 is the artwork
		/// manifest that every version wrote first, listing at least the other payloads.
		std::optional<std::vector<std::string>> cachePayloads(Directory & cache)
		{
			auto names=entryNames(cache);
			const std::set<std::string> present(names.begin(),names.end());
			for(size_t i=0;i<present.size();++i)
				if(!present.count(payloadName(i)))
					return std::nullopt;
			if(present.empty())
				return names;

			constexpr ui64 manifestLimit=64*1024*1024;
			const auto bytes=readFile(cache,payloadName(0),manifestLimit);
			JsonParsingSettings parsing;
			parsing.mode=JsonParsingSettings::JsonFormatMode::JSON;
			parsing.strict=false;
			JsonParser parser(reinterpret_cast<const char *>(bytes.data()),bytes.size(),parsing);
			const auto manifest=parser.parse("manifest of an old artwork cache");
			const bool ours=parser.isValid() && manifest.isStruct() && manifest["format"].isNumber() && manifest["format"].Float()==1
				&& manifest["entries"].isVector() && present.size()<=manifest["entries"].Vector().size()+1;
			return ours ? std::optional(std::move(names)) : std::nullopt;
		}

		using Clock=std::chrono::steady_clock;

		bool isPlainDirectory(const fs::path & location)
		{
			return boost::filesystem::is_directory(boost::filesystem::symlink_status(
				boost::filesystem::path(detail::nativeCachePath(location).native())));
		}

		enum class Removal { DONE, KEPT, OUT_OF_TIME };

		Removal removeCache(Directory & parent,const std::string & name,Clock::time_point deadline)
		{
			{
				// On Windows the directory handle must close before the directory can go.
				Directory cache(parent.path/name);
				const auto payloads=isStageName(name) ? stagePayloads(cache) : cachePayloads(cache);
				if(!payloads)
					return Removal::KEPT;
				for(const auto & payload:*payloads)
				{
					if(Clock::now()>=deadline)
						return Removal::OUT_OF_TIME;
					cache.removeFile(payload);
				}
			}
			parent.removeEmpty(name);
			return Removal::DONE;
		}

		/// Returns false when the time is up.
		bool removeCaches(const fs::path & location,Clock::time_point deadline)
		{
			Directory parent(location);
			for(const auto & name:entryNames(parent))
			{
				auto result=Removal::KEPT;
				try
				{
					if((isCacheName(name) || isStageName(name)) && isPlainDirectory(location/name))
						result=removeCache(parent,name,deadline);
				}
				catch(const std::exception & error)
				{
					logGlobal->warn("Could not remove %s from the old artwork cache: %s",name,error.what());
					continue;
				}
				if(result==Removal::OUT_OF_TIME)
					return false;
				if(result==Removal::DONE)
					logGlobal->info("Removed the old artwork cache %s",name);
				else
					logGlobal->info("Kept %s in the old artwork cache: not recognised as written by this game",name);
			}
			return true;
		}
	}

	void removeObsoleteArtCaches(const boost::filesystem::path & cacheRoot,std::chrono::milliseconds budget) noexcept
	{
		try
		{
			const auto artRoot=fs::path(cacheRoot.native())/"new-horizons-art";
			if(!isPlainDirectory(artRoot))
				return;
			const auto deadline=Clock::now()+budget;
			{
				Directory root(artRoot);
#ifndef _WIN32
				struct stat info
				{
				};
				check(::fstat(root.handle,&info)==0 && info.st_uid==::geteuid() && !(info.st_mode&(S_IWGRP|S_IWOTH)));
#endif
				PreparationLock lock(root,"v1.prepare.lock");
				for(const std::string name:{"v1.staging","v1"})
				{
					if(!isPlainDirectory(artRoot/name))
						continue;
					if(!removeCaches(artRoot/name,deadline))
					{
						logGlobal->info("More of the old artwork cache is removed at the next start");
						return;
					}
					if(entryNames(Directory(artRoot/name)).empty())
						root.removeEmpty(name);
				}
#ifndef _WIN32
				// Windows deletes the lock file itself when the handle closes.
				if(entryNames(root).size()==1)
					root.removeFile("v1.prepare.lock");
#endif
			}
			if(entryNames(Directory(artRoot)).empty())
				Directory(artRoot.parent_path()).removeEmpty(artRoot.filename().string());
		}
		catch(const std::exception & error)
		{
			logGlobal->warn("The old artwork cache was left in place: %s",error.what());
		}
	}
}

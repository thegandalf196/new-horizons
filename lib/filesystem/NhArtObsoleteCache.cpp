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
			void make(const std::string & name)
			{
#ifdef _WIN32
				check(CreateDirectoryW(detail::nativeCachePath(path/name).c_str(),nullptr) || GetLastError()==ERROR_ALREADY_EXISTS);
#else
				check(::mkdirat(handle,name.c_str(),0700)==0 || errno==EEXIST);
#endif
			}
			/// Moves one entry here in a single step that also survives a power cut. Never replaces anything.
			void moveHere(Directory & from,const std::string & source,const std::string & target)
			{
#ifdef _WIN32
				check(MoveFileExW(detail::nativeCachePath(from.path/source).c_str(),
					detail::nativeCachePath(path/target).c_str(),MOVEFILE_WRITE_THROUGH));
#else
				struct stat info
				{
				};
				check(::fstatat(handle,target.c_str(),&info,AT_SYMLINK_NOFOLLOW)<0 && errno==ENOENT);
				check(::renameat(from.handle,source.c_str(),handle,target.c_str())==0);
				check(::fsync(handle)==0 && ::fsync(from.handle)==0);
#endif
			}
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
		/// owning process exits for any reason (crash, kill, Ctrl+C). It keeps this
		/// removal away from an older version that is preparing a cache, not from one
		/// that is being played: older versions leave no mark on a cache in use.
		/// The launch scripts' profile lock keeps two games off one profile.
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
		const std::string finishedFolder="v1";
		const std::string stagingFolder="v1.staging";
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

		/// Whether the directory provably is a finished cache.
		/// The proof: it holds only payload-0 ... payload-N without a gap, and payload-0 is the artwork
		/// manifest that every version wrote first, listing at least the other payloads.
		bool isOwnCache(Directory & cache)
		{
			const auto names=entryNames(cache);
			const std::set<std::string> present(names.begin(),names.end());
			for(size_t i=0;i<present.size();++i)
				if(!present.count(payloadName(i)))
					return false;
			if(present.empty())
				return true;

			constexpr ui64 manifestLimit=64*1024*1024;
			const auto bytes=readFile(cache,payloadName(0),manifestLimit);
			JsonParsingSettings parsing;
			parsing.mode=JsonParsingSettings::JsonFormatMode::JSON;
			parsing.strict=false;
			JsonParser parser(reinterpret_cast<const char *>(bytes.data()),bytes.size(),parsing);
			const auto manifest=parser.parse("manifest of an old artwork cache");
			return parser.isValid() && manifest.isStruct() && manifest["format"].isNumber() && manifest["format"].Float()==1
				&& manifest["entries"].isVector() && present.size()<=manifest["entries"].Vector().size()+1;
		}

		using Clock=std::chrono::steady_clock;

		bool isPlainDirectory(const fs::path & location)
		{
			return boost::filesystem::is_directory(boost::filesystem::symlink_status(
				boost::filesystem::path(detail::nativeCachePath(location).native())));
		}

		void logKept(const std::string & name)
		{
			logGlobal->info("Kept %s in the old artwork cache: not recognised as written by this game",name);
		}

		/// Moves every finished cache to the staging folder. An older version treats an incomplete cache as an
		/// error at each of its starts, but clears the staging folder itself. So a cache leaves its final name
		/// complete and in one step, and files are deleted only in the staging folder.
		/// Returns false when the time is up.
		bool retireCaches(Directory & root,Clock::time_point deadline)
		{
			Directory caches(root.path/finishedFolder);
			for(const auto & name:entryNames(caches))
			{
				if(Clock::now()>=deadline)
					return false;
				try
				{
					const auto isOurs=[&]()
					{
						// Windows cannot move a folder whose handle is open, so it closes here.
						Directory cache(caches.path/name);
						return isOwnCache(cache);
					};
					if(!isCacheName(name) || !isPlainDirectory(caches.path/name) || !isOurs())
					{
						logKept(name);
						continue;
					}
					root.make(stagingFolder);
					Directory staging(root.path/stagingFolder);
					staging.moveHere(caches,name,name+boost::filesystem::unique_path(std::string(stagePattern)).string());
				}
				catch(const std::exception & error)
				{
					logGlobal->warn("Could not remove %s from the old artwork cache: %s",name,error.what());
				}
			}
			return true;
		}

		/// Returns false when the time is up.
		bool removeStages(Directory & root,Clock::time_point deadline)
		{
			Directory staging(root.path/stagingFolder);
			for(const auto & name:entryNames(staging))
			{
				try
				{
					if(!isStageName(name) || !isPlainDirectory(staging.path/name))
					{
						logKept(name);
						continue;
					}
					{
						// On Windows the directory handle must close before the directory can go.
						Directory stage(staging.path/name);
						const auto payloads=stagePayloads(stage);
						if(!payloads)
						{
							logKept(name);
							continue;
						}
						for(const auto & payload:*payloads)
						{
							if(Clock::now()>=deadline)
								return false;
							stage.removeFile(payload);
						}
					}
					staging.removeEmpty(name);
					logGlobal->info("Removed the old artwork cache %s",name);
				}
				catch(const std::exception & error)
				{
					logGlobal->warn("Could not remove %s from the old artwork cache: %s",name,error.what());
				}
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
				const auto run=[&](const std::string & folder,const auto & step)
				{
					if(!isPlainDirectory(artRoot/folder))
						return true;
					if(!step(root,deadline))
						return false;
					if(entryNames(Directory(artRoot/folder)).empty())
						root.removeEmpty(folder);
					return true;
				};
				if(!run(finishedFolder,retireCaches) || !run(stagingFolder,removeStages))
				{
					logGlobal->info("More of the old artwork cache is removed at the next start");
					return;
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

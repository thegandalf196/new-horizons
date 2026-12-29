/*
 * CNhArtLoader.h, part of VCMI engine
 *
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once

#include "ISimpleResourceLoader.h"
#include "ResourcePath.h"
namespace nhart { class VerifiedPack; }

/// Mounts the resources of the verified artwork package. Reads come from the package itself;
/// nothing is extracted to disk. Safe to use from several threads, each with its own stream.
class DLL_LINKAGE CNhArtLoader : public ISimpleResourceLoader
{
public:
	CNhArtLoader(std::string mountPoint, boost::filesystem::path archive);
	std::unique_ptr<CInputStream> load(const ResourcePath & resourceName) const override;
	bool existsResource(const ResourcePath & resourceName) const override;
	std::string getMountPoint() const override;
	void updateFilteredFiles(std::function<bool(const std::string &)> filter) override {}
	std::unordered_set<ResourcePath> getFilteredFiles(std::function<bool(const ResourcePath &)> filter) const override;
	std::string getFullFileURI(const ResourcePath & resourceName) const override;
	std::time_t getLastWriteTime(const ResourcePath & resourceName) const override;

private:
	boost::filesystem::path archive;
	std::string mountPoint;
	std::shared_ptr<const nhart::VerifiedPack> pack;
	std::time_t lastWriteTime;
	std::unordered_map<ResourcePath, size_t> entries; ///< Index into the records of the pack.
};

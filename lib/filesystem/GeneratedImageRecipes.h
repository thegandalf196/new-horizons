/*
 * GeneratedImageRecipes.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once
#include "ResourcePath.h"
#include <functional>
#include <span>
#include <string>
#include <string_view>

namespace generatedImageRecipes
{
/// Physical inputs only: these recipes never use generated resources or aliases.
struct DLL_LINKAGE CreaturePortrait
{
	std::string_view output;
	std::string_view source;
	EResType sourceType;
	std::string_view backdrop;
};
DLL_LINKAGE std::span<const CreaturePortrait> creaturePortraits();
DLL_LINKAGE const CreaturePortrait * findCreaturePortrait(std::string_view image);
/// A faction Tent icon the client composes at load time from one installed original sprite.
struct DLL_LINKAGE SupportTentIcon
{
	std::string_view file;
	std::string_view sourceAnimation;
};
DLL_LINKAGE std::span<const std::string_view> supportTentFactions();
DLL_LINKAGE std::span<const SupportTentIcon> supportTentIcons();
DLL_LINKAGE std::string supportTentIconPath(std::string_view faction, std::string_view file);
DLL_LINKAGE const SupportTentIcon * findSupportTentIcon(std::string_view image);
/// The caller supplies ordinary scope-aware physical resource presence checks.
/// Source type is exact; backdrop alternatives match the existing portrait compositor.
DLL_LINKAGE bool hasPhysicalDependencies(std::string_view image,
	const std::function<bool(const ResourcePath &)> & exists);
}

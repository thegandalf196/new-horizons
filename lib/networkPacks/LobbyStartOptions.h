/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../StartInfo.h"

/// Only the live request and its acknowledgement carry a growth selection.
/// StartInfo, saved lobby metadata and replay snapshots retain their existing
/// layout. The initialized game carries the effective value in map settings.
namespace lobbyStartOptions
{
template<typename Handler>
void serializeRequest(Handler & h, ExtraOptionsInfo & options)
{
	if(h.saving)
		options.validateRecruitmentGrowth();
	h & options;
	h & options.recruitmentGrowthPercent;
	if(!h.saving)
		options.validateRecruitmentGrowth();
}

template<typename Handler>
void serializeUpdate(Handler & h, LobbyState & state, bool & refreshList)
{
	if(h.saving && state.si)
		state.si->extraOptionsInfo.validateRecruitmentGrowth();
	h & state;
	h & refreshList;
	if(state.si)
	{
		h & state.si->extraOptionsInfo.recruitmentGrowthPercent;
		if(!h.saving)
			state.si->extraOptionsInfo.validateRecruitmentGrowth();
	}
}
}

/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <memory>
class CGameState;
struct CaravanUpdate;

/// Retains only prepared storage. Caller owns world, packet and graph lifetimes,
/// an exclusive state lease, and nonreentrant native graph preparation.
class DLL_LINKAGE PreparedCaravanUpdate
{
public:
	struct Data;
	PreparedCaravanUpdate(CGameState & state, const CaravanUpdate & packet, bool recordReplay = true);
	~PreparedCaravanUpdate();
	bool readyToCommit() const noexcept;
	bool commit() noexcept;
private:
	std::unique_ptr<Data> data;
};

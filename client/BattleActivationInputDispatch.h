/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

// The authoritative activation begins before start-slot effects. Input and its
// recipient observation are released only by the subsequent ready fence.
template<typename NotifyReason, typename Prepare, typename Finish, typename RequestInput>
void dispatchBattleActivationInput(bool preparing, bool ready, NotifyReason && notifyReason,
	Prepare && prepare, Finish && finish, RequestInput && requestInput)
{
	if(ready)
		finish();
	else
		notifyReason();

	if(preparing)
	{
		prepare();
		return;
	}
	requestInput();
}

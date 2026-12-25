/*
 * PointerTables.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <cstddef>

namespace pointerTables
{
/// Empties a hash table that a connection fills anew for every packet. Clearing walks the whole array of
/// buckets, and the table keeps the array of its largest packet: after the one that starts a game, every small
/// packet would pay for that size again. A table that grew large is therefore replaced.
template<typename Table>
void forget(Table & table)
{
	constexpr size_t keptBuckets = 256;
	if(table.bucket_count() > keptBuckets)
		Table().swap(table);
	else
		table.clear();
}
}

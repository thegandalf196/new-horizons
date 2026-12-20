/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class IGameInfoCallback;

namespace NK2AI
{
class Nullkiller;

/// Captured policy switch for reproducible AI comparisons under identical rules.
bool governorAdministrationEnabled(const IGameInfoCallback & callback);

/// Appoint only resident scouts after the ordinary planning roles are known.
void appointResidentGovernors(Nullkiller & ai);

/// Keep peaceful resident governors available for dawn service without recall.
void reserveResidentGovernors(Nullkiller & ai);
}

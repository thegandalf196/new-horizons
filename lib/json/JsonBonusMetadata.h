/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
struct Bonus;
class JsonNode;

namespace JsonUtils
{
/// Parse optional provenance and status fields after the caller has resolved
/// the bonus source. Strict field checks precede limiter/updater admission.
void parseBonusMetadata(const JsonNode & ability, Bonus * bonus);
}

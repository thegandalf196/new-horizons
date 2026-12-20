/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "UnitEffect.h"
#include "../../../bonuses/Bonus.h"
#include <functional>
#include <optional>

namespace nativeEvents { struct Context; }
namespace spells::effects::native
{
class DLL_LINKAGE Timed final : public UnitEffect
{
public:
	explicit Timed(bool bindPatch = true, bool shieldPatch = true) : bindPatch(bindPatch), shieldPatch(shieldPatch) {}
	ResistanceShareKind resistanceShareKind() const override { return ResistanceShareKind::Timed; }
	void apply(ServerCallback *, const Mechanics *, const Target &) const override;
	/// Raw descriptor safety before recipient enumeration, including empty aims.
	bool supportsFiniteForecastPayload() const;
	/// Current numeric records only; unsupported descriptors have no read-only plan.
	/// `combinedDurations` also reads a list of durations, such as Blind's.
	std::optional<std::vector<Bonus>> preparedRecipientBonuses(const Mechanics *, const battle::Unit *,
		bool combinedDurations = false) const;
	/// What apply gives the unit: every descriptor materialized as the server does, finished as
	/// the packet recorder finishes it. Empty when the cast is not allowed.
	std::optional<std::vector<Bonus>> landedBonuses(const Mechanics *, const battle::Unit *) const;
	/// Whether a new cast adds to the effect the stack holds rather than replacing it.
	bool cumulative() const { return parameters["cumulative"].Bool(); }
	ForecastImplementation forecastImplementation(const Mechanics *) const override { return ForecastImplementation::CANONICAL_TIMED; }
private:
	struct CastPlan
	{
		bool allowed = true;
		std::string key;
		JsonMap converted;
		std::optional<Bonus> prepared;
		std::string_view preparedKey;
	};
	struct RecipientPlan
	{
		JsonMap buffer;
		std::optional<Bonus> prepared;
		std::string_view preparedKey;
	};
	CastPlan prepareCast(const Mechanics *) const;
	RecipientPlan prepareRecipient(const Mechanics *, const battle::Unit *, const CastPlan &) const;
	static bool slowSpeed(const Mechanics &);
	std::optional<std::vector<Bonus>> recipientBonuses(const Mechanics *, const battle::Unit *, bool numericOnly,
		const std::function<std::optional<Bonus>(const JsonNode &)> & materialize) const;
	bool bindPatch, shieldPatch;
	JsonMap convert(const Mechanics *) const;
	void specialty(const Mechanics *, const battle::Unit *, JsonMap &, double * preparedValue = nullptr) const;
	void recipientPower(const Mechanics *, const battle::Unit *, const std::string &, JsonMap &) const;
	void describe(const nativeEvents::Context &, const battle::Unit *, const std::string &, const JsonMap &) const;
	/// The descriptors with the value and rounds the stack holds after they were
	/// applied, so the log states what Magic Resistance left of them.
	static JsonMap applied(const nativeEvents::Context &, const Mechanics &, const battle::Unit &, JsonMap);
};
}

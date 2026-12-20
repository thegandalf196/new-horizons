/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

/// Presentation clock of the Elemental Tides sky orb: when it materialises,
/// which pre-rendered frame it shows and how a tide change hands over.
/// Pure state: it reads no game data, blocks nothing and is advanced only by
/// the battlefield tick, so a redraw can never replay or skip a transition.
class TideOrbTimeline
{
public:
	struct Layout
	{
		int idleFrames = 1;
		int enterFrames = 1;
		uint32_t frameMs = 90; ///< idle loop frame time
		uint32_t delayMs = 400; ///< battlefield is visible this long before the first orb materialises
		uint32_t enterMs = 800;
		uint32_t leaveMs = 300;
	};

	/// One orb to draw this frame.
	struct View
	{
		int element = 0;
		bool entranceRow = false; ///< frame indexes the scale-in row instead of the idle loop
		int frame = 0;
		double alpha = 1.0;
		double scale = 1.0; ///< size of the orb relative to its settled size
		double pulse = 0.0; ///< 0..1 materialisation glow in the element's colour
	};

	explicit TideOrbTimeline(const Layout & layout)
		: layout(layout)
	{
	}

	/// The battlefield has been drawn: the first orb may start its delay.
	void onRender() { rendered = true; }

	/// 'transitionRate' scales entrance and hand-over with the battle animation speed;
	/// 'idleRate' scales the idle swirl (a hovered orb swirls a little faster).
	void advance(std::optional<int> target, uint32_t msPassed, double transitionRate = 1.0, double idleRate = 1.0)
	{
		retarget(target);
		if(!rendered || phase == Phase::HIDDEN)
			return;
		if(phase == Phase::IDLE)
		{
			idleMs += msPassed * idleRate;
			idleMs = std::fmod(idleMs, static_cast<double>(layout.frameMs) * std::max(1, layout.idleFrames));
			return;
		}
		// A long frame (asset loading, a covered window) pauses a transition instead of skipping it.
		phaseMs += std::min<uint32_t>(msPassed, MAX_TRANSITION_STEP_MS) * transitionRate;
		if(phase == Phase::WAITING && phaseMs >= layout.delayMs)
			enter(Phase::ENTERING);
		else if(phase == Phase::LEAVING && phaseMs >= layout.leaveMs)
		{
			leaving.reset();
			enter(Phase::ENTERING);
		}
		else if(phase == Phase::ENTERING && phaseMs >= layout.enterMs)
		{
			idleMs = 0.0;
			enter(Phase::IDLE);
		}
	}

	/// Element whose tide is in effect, for status text and the popup; empty until it is on screen.
	std::optional<int> presented() const
	{
		return phase == Phase::HIDDEN || phase == Phase::WAITING ? std::nullopt : shown;
	}

	bool settled() const { return phase == Phase::IDLE; }

	/// The orb of the tide in effect, once it has started to materialise.
	std::optional<View> shownView() const
	{
		if(!shown || (phase != Phase::ENTERING && phase != Phase::IDLE))
			return std::nullopt;
		View view;
		view.element = *shown;
		if(phase == Phase::IDLE)
		{
			view.frame = std::min(layout.idleFrames - 1, static_cast<int>(idleMs / layout.frameMs));
			return view;
		}
		const double u = progress(layout.enterMs);
		view.entranceRow = true;
		view.frame = std::min(layout.enterFrames - 1, static_cast<int>(u * layout.enterFrames));
		view.alpha = std::min(1.0, u / ENTER_OPAQUE_AT);
		view.scale = ENTER_START_SCALE + (1.0 - ENTER_START_SCALE) * (1.0 - std::pow(1.0 - u, 3.0));
		const double swell = std::sin(u * PI);
		view.pulse = swell * swell;
		return view;
	}

	/// The previous tide's orb while it shrinks away.
	std::optional<View> leavingView() const
	{
		if(!leaving || phase != Phase::LEAVING)
			return std::nullopt;
		const double u = progress(layout.leaveMs);
		View view;
		view.element = *leaving;
		view.entranceRow = true;
		view.frame = std::clamp(static_cast<int>((1.0 - u) * layout.enterFrames), 0, layout.enterFrames - 1);
		view.alpha = 1.0 - u;
		view.scale = 1.0 - (1.0 - ENTER_START_SCALE) * u * u;
		return view;
	}

private:
	enum class Phase : uint8_t
	{
		HIDDEN,
		WAITING,
		LEAVING,
		ENTERING,
		IDLE
	};

	static constexpr double PI = 3.14159265358979323846;
	static constexpr uint32_t MAX_TRANSITION_STEP_MS = 50;
	static constexpr double ENTER_OPAQUE_AT = 0.5;
	static constexpr double ENTER_START_SCALE = 0.4;

	Layout layout;
	std::optional<int> shown;
	std::optional<int> leaving;
	Phase phase = Phase::HIDDEN;
	double phaseMs = 0.0;
	double idleMs = 0.0;
	bool rendered = false;

	void enter(Phase next)
	{
		phase = next;
		phaseMs = 0.0;
	}

	double progress(uint32_t duration) const
	{
		return duration == 0 ? 1.0 : std::clamp(phaseMs / duration, 0.0, 1.0);
	}

	void retarget(std::optional<int> target)
	{
		if(target == shown)
			return;
		if(!target)
		{
			shown.reset();
			leaving.reset();
			enter(Phase::HIDDEN);
			return;
		}
		// Only an orb that is on screen needs to leave; one already leaving keeps going.
		if(phase == Phase::ENTERING || phase == Phase::IDLE)
		{
			leaving = shown;
			enter(Phase::LEAVING);
		}
		else if(phase == Phase::HIDDEN)
			enter(Phase::WAITING);
		shown = target;
	}
};

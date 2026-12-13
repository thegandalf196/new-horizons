/*
 * TideOrbTimelineTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "../battle/TideOrbTimeline.h"
#include <iostream>
#include <stdexcept>

static void require(bool condition, const char * message)
{
	if(!condition)
		throw std::runtime_error(message);
}

static TideOrbTimeline::Layout layout()
{
	TideOrbTimeline::Layout result;
	result.idleFrames = 16;
	result.enterFrames = 8;
	result.frameMs = 90;
	result.delayMs = 400;
	result.enterMs = 800;
	result.leaveMs = 300;
	return result;
}

static void run(TideOrbTimeline & timeline, int element, uint32_t ms, double rate = 1.0)
{
	for(uint32_t done = 0; done < ms; done += 10)
		timeline.advance(element, 10, rate);
}

static void entranceWaitsForTheBattlefieldAndPlaysOnce()
{
	TideOrbTimeline timeline(layout());
	run(timeline, 2, 5000);
	require(!timeline.shownView() && !timeline.presented(), "Nothing materialises before the battlefield is drawn");
	timeline.onRender();
	run(timeline, 2, 390);
	require(!timeline.shownView() && !timeline.presented(), "The orb waits while the battlefield settles");
	run(timeline, 2, 20);
	auto view = timeline.shownView();
	require(view && view->entranceRow && view->frame == 0 && view->alpha < 0.1 && view->scale < 0.5,
		"The entrance starts small and transparent on the scale-in row");
	require(timeline.presented() == 2, "A materialising orb already answers hover and popup");
	double lastScale = 0.0;
	int lastFrame = 0;
	bool flared = false;
	for(int step = 0; step < 78; ++step)
	{
		timeline.advance(2, 10);
		view = timeline.shownView();
		require(view && view->entranceRow, "The entrance stays on its row until it is done");
		require(view->scale >= lastScale && view->frame >= lastFrame, "Scale-in never runs backwards");
		require(view->alpha >= 0.0 && view->alpha <= 1.0 && view->pulse >= 0.0 && view->pulse <= 1.0, "Bounded blend values");
		flared = flared || view->pulse > 0.95;
		lastScale = view->scale;
		lastFrame = view->frame;
	}
	require(flared && lastFrame == 7 && view->alpha == 1.0, "One glow flare, last entrance frame fully opaque");
	run(timeline, 2, 20);
	view = timeline.shownView();
	require(timeline.settled() && view && !view->entranceRow && view->frame == 0 && view->scale == 1.0 && view->pulse == 0.0,
		"The entrance settles into idle frame 0");
	for(int redraw = 0; redraw < 100; ++redraw)
		timeline.onRender();
	require(timeline.settled(), "Redraws never replay the entrance");
}

static void idleLoopsSeamlessly()
{
	TideOrbTimeline timeline(layout());
	timeline.onRender();
	run(timeline, 0, 1300);
	require(timeline.settled(), "Settled after delay and entrance");
	int previous = timeline.shownView()->frame;
	int wraps = 0;
	for(int step = 0; step < 16 * 9 * 3; ++step)
	{
		timeline.advance(0, 10);
		const int frame = timeline.shownView()->frame;
		require(frame == previous || frame == (previous + 1) % 16, "The idle loop only steps to the next frame");
		wraps += frame < previous ? 1 : 0;
		previous = frame;
	}
	require(wraps == 3, "Sixteen frames of 90 ms loop every 1440 ms");
	timeline.advance(0, 1440 * 1000 + 45);
	require(timeline.shownView()->frame == previous, "A very long frame keeps the loop phase");
}

static void tideChangeHandsOver()
{
	TideOrbTimeline timeline(layout());
	timeline.onRender();
	run(timeline, 0, 1400);
	timeline.advance(1, 10);
	auto leaving = timeline.leavingView();
	require(leaving && leaving->element == 0 && leaving->alpha > 0.9, "The old orb starts to leave at full strength");
	require(!timeline.shownView() && timeline.presented() == 1, "The new tide is in effect while its orb waits its turn");
	run(timeline, 1, 150);
	leaving = timeline.leavingView();
	require(leaving && leaving->alpha < 0.6 && leaving->scale < 1.0 && leaving->entranceRow, "The old orb shrinks and fades");
	run(timeline, 1, 150);
	require(!timeline.leavingView() && timeline.shownView() && timeline.shownView()->element == 1
		&& timeline.shownView()->entranceRow, "Then the new orb materialises");
	run(timeline, 1, 800);
	require(timeline.settled() && timeline.shownView()->element == 1, "And settles");

	// A second change while the old orb is still leaving keeps one hand-over.
	timeline.advance(2, 10);
	run(timeline, 3, 100);
	require(timeline.leavingView() && timeline.leavingView()->element == 1, "The orb on screen keeps leaving");
	run(timeline, 3, 250);
	require(timeline.shownView() && timeline.shownView()->element == 3, "Only the latest tide materialises");
	timeline.advance(std::nullopt, 10);
	require(!timeline.shownView() && !timeline.leavingView() && !timeline.presented(), "No tide, no orb");
}

static void speedAndStallsAreBounded()
{
	TideOrbTimeline fast(layout());
	fast.onRender();
	run(fast, 0, 610, 2.0);
	require(fast.settled(), "A doubled transition rate halves delay and entrance");

	TideOrbTimeline stalled(layout());
	stalled.onRender();
	stalled.advance(0, 60000);
	require(!stalled.shownView(), "One long frame cannot skip the delay");
	run(stalled, 0, 400);
	stalled.advance(0, 60000);
	require(stalled.shownView() && stalled.shownView()->entranceRow, "One long frame cannot skip the entrance");

	TideOrbTimeline::Layout still;
	TideOrbTimeline single(still);
	single.onRender();
	run(single, 0, 2000);
	require(single.settled() && single.shownView()->frame == 0, "A one-frame layout (still orb) stays on frame 0");
}

int main()
{
	try
	{
		entranceWaitsForTheBattlefieldAndPlaysOnce();
		idleLoopsSeamlessly();
		tideChangeHandsOver();
		speedAndStallsAreBounded();
	}
	catch(const std::exception & error)
	{
		std::cerr << "FAIL: " << error.what() << '\n';
		return 1;
	}
	std::cout << "PASS: tide orb entrance, idle loop, hand-over and stall bounds\n";
	return 0;
}

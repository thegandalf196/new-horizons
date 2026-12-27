/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../render/TranslucentPixel.h"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace
{
void require(bool condition, const char * message)
{
	if(!condition)
		throw std::runtime_error(message);
}
}

int main()
{
	try
	{
		const TranslucentPixel nothing{};
		const TranslucentPixel shadow{0, 0, 0, 128};
		const TranslucentPixel edge{0, 0, 0, 64};

		require(layOver(shadow, nothing) == shadow, "A shadow on an empty picture must stay half transparent");
		require(layOver(edge, nothing) == edge, "The edge of a shadow on an empty picture must stay faint");
		require(layOver(nothing, nothing) == nothing, "Nothing on nothing must stay nothing");
		require(layOver(nothing, {10, 20, 30, 40}) == TranslucentPixel{10, 20, 30, 40}, "Nothing must not change a pixel");
		require(layOver({10, 20, 30, 255}, shadow) == TranslucentPixel{10, 20, 30, 255}, "An opaque pixel must cover what is below");
		require(layOver({10, 20, 30, 64}, nothing) == TranslucentPixel{10, 20, 30, 64}, "The color must not mix with the color of an empty pixel");

		const auto onWhite = layOver(shadow, {255, 255, 255, 255});
		require(onWhite[3] == 255 && onWhite[0] == 127, "On an opaque picture a shadow darkens and the picture stays opaque");

		const auto twice = layOver(shadow, shadow);
		require(twice[3] == 192, "Two shadows must add up without becoming opaque");

		for(int over = 0; over < 256; ++over)
			for(int under = 0; under < 256; ++under)
			{
				const auto alpha = layOver({200, 200, 200, static_cast<uint8_t>(over)}, {200, 200, 200, static_cast<uint8_t>(under)});
				require(alpha[3] >= std::max(over, under), "Laying a pixel on top must not make a picture more transparent");
				require((over == 0 && under == 0) || alpha[0] == 200, "Two pixels of one color must keep it");
			}
	}
	catch(const std::exception & error)
	{
		std::cerr << error.what() << '\n';
		return EXIT_FAILURE;
	}
	return EXIT_SUCCESS;
}

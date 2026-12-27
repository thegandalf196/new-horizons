/*
 * VideoFrameBufferTest.cpp, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "../VideoFrameBuffer.h"

#include <algorithm>
#include <cstdio>

extern "C" {
#include <libswscale/swscale.h>
}

namespace
{
/// Converts a picture as the video player does and returns how many bytes behind the output changed, or -1.
int bytesWrittenBehind(int width, int height, AVPixelFormat format)
{
	VideoFrameBuffer source(width, height, AV_PIX_FMT_YUV420P);
	VideoFrameBuffer output(width, height, format);
	std::fill_n(source.data[0], av_image_get_buffer_size(AV_PIX_FMT_YUV420P, width, height, 1), uint8_t(100));
	uint8_t * spare = output.data[0] + av_image_get_buffer_size(format, width, height, 1);

	SwsContext * context = sws_getContext(width, height, AV_PIX_FMT_YUV420P, width, height, format, SWS_BICUBIC, nullptr, nullptr, nullptr);
	if(!context)
		return -1;

	int written = 0;
	for(const uint8_t fill : {uint8_t(0xA5), uint8_t(0x5A)})
	{
		std::fill_n(spare, VideoFrameBuffer::SPARE_BYTES, fill);
		sws_scale(context, source.data, source.linesize, 0, height, output.data, output.linesize);
		for(int index = 0; index < static_cast<int>(VideoFrameBuffer::SPARE_BYTES); ++index)
			if(spare[index] != fill)
				written = std::max(written, index + 1);
	}
	sws_freeContext(context);
	return written;
}
}

int main()
{
	struct Size { int width; int height; };
	bool passed = true;
	// 200x116 are the videos of the campaign screen, 800x600 those of the campaigns
	for(const auto size : {Size{200, 116}, Size{800, 600}, Size{199, 115}, Size{8, 8}})
		for(const auto format : {AV_PIX_FMT_RGB32, AV_PIX_FMT_YUV420P})
		{
			const int written = bytesWrittenBehind(size.width, size.height, format);
			std::printf("%dx%d format %d: %d bytes behind the picture\n", size.width, size.height, static_cast<int>(format), written);
			// Half of the spare bytes untouched: the writes ended well inside the memory.
			passed = passed && written >= 0 && written <= static_cast<int>(VideoFrameBuffer::SPARE_BYTES / 2);
		}
	return passed ? 0 : 1;
}

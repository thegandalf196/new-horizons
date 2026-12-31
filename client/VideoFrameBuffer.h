/*
 * VideoFrameBuffer.h, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <new>
#include <stdexcept>

extern "C" {
#include <libavutil/imgutils.h>
#include <libavutil/mem.h>
}

/// Memory for one picture that sws_scale() writes. Its vector code may write past the last pixel
/// (http://trac.ffmpeg.org/ticket/9254), as it does for the 200x116 videos of the campaign screen,
/// so the picture is followed by spare bytes.
class VideoFrameBuffer
{
public:
	static constexpr size_t SPARE_BYTES = 1024;

	uint8_t * data[4] = {};
	int linesize[4] = {};

	VideoFrameBuffer(int width, int height, AVPixelFormat format)
	{
		const int pictureBytes = av_image_get_buffer_size(format, width, height, 1);
		if(pictureBytes <= 0)
			throw std::runtime_error("Invalid size of a video picture");
		memory = static_cast<uint8_t *>(av_malloc(static_cast<size_t>(pictureBytes) + SPARE_BYTES));
		if(!memory)
			throw std::bad_alloc();
		av_image_fill_arrays(data, linesize, memory, format, width, height, 1);
	}

	~VideoFrameBuffer() { av_free(memory); }

	VideoFrameBuffer(const VideoFrameBuffer &) = delete;
	VideoFrameBuffer & operator=(const VideoFrameBuffer &) = delete;

private:
	uint8_t * memory = nullptr;
};

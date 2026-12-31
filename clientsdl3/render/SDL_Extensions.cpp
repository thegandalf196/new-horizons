/*
 * SDL_Extensions.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "SDL_Extensions.h"

#include "SDL_PixelAccess.h"

#include "GameEngine.h"
#include "render/Graphics.h"
#include "IImage.h"
#include "IScreenHandler.h"
#include "render/Colors.h"
#include "render/OutlineMask.h"
#include "render/RememberedLandTone.h"
#include "CMT.h"
#include "xBRZ/xbrz.h"

#include "lib/GameConstants.h"

#include <cstring>

#include <tbb/parallel_for.h>
#include <tbb/parallel_reduce.h>
#include <tbb/blocked_range2d.h>

#include <SDL3/SDL_render.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_thread.h>

const SDL_PixelFormatDetails * CSDL_Ext::getFormat(const SDL_Surface * surface)
{
	return SDL_GetPixelFormatDetails(surface->format);
}

int CSDL_Ext::getBytesPerPixel(const SDL_Surface * surface)
{
	return getFormat(surface)->bytes_per_pixel;
}

int CSDL_Ext::getBitsPerPixel(const SDL_Surface * surface)
{
	return getFormat(surface)->bits_per_pixel;
}

SDL_Palette * CSDL_Ext::getPalette(const SDL_Surface * surface)
{
	return SDL_GetSurfacePalette(const_cast<SDL_Surface *>(surface));
}

uint32_t CSDL_Ext::mapColor(const SDL_Surface * surface, SDL_Color color)
{
	return SDL_MapRGBA(getFormat(surface), getPalette(surface), color.r, color.g, color.b, color.a);
}

SDL_Color CSDL_Ext::getColor(const SDL_Surface * surface, uint32_t pixel)
{
	SDL_Color result;
	SDL_GetRGBA(pixel, getFormat(surface), getPalette(surface), &result.r, &result.g, &result.b, &result.a);
	return result;
}

Rect CSDL_Ext::fromSDL(const SDL_Rect & rect)
{
	return Rect(Point(rect.x, rect.y), Point(rect.w, rect.h));
}

SDL_Rect CSDL_Ext::toSDL(const Rect & rect)
{
	SDL_Rect result;
	result.x = rect.x;
	result.y = rect.y;
	result.w = rect.w;
	result.h = rect.h;
	return result;
}

SDL_FRect CSDL_Ext::toSDLFloat(const Rect & rect)
{
	SDL_FRect result;
	result.x = rect.x;
	result.y = rect.y;
	result.w = rect.w;
	result.h = rect.h;
	return result;
}

ColorRGBA CSDL_Ext::fromSDL(const SDL_Color & color)
{
	return { color.r, color.g, color.b, color.a };
}

SDL_Color CSDL_Ext::toSDL(const ColorRGBA & color)
{
	SDL_Color result;
	result.r = color.r;
	result.g = color.g;
	result.b = color.b;
	result.a = color.a;

	return result;
}

SDL_Surface * CSDL_Ext::newSurface(const Point & dimensions)
{
	return newSurface(dimensions, nullptr);
}

SDL_Surface * CSDL_Ext::newSurface(const Point & dimensions, SDL_Surface * mod) //creates new surface, with flags/format same as in surface given
{
	SDL_Surface * ret = nullptr;

	if (mod != nullptr)
		ret = SDL_CreateSurface(dimensions.x, dimensions.y, mod->format);
	else
		ret = SDL_CreateSurface(dimensions.x, dimensions.y, SDL_PIXELFORMAT_ARGB8888);

	if(ret == nullptr)
	{
		const char * error = SDL_GetError();

		std::string messagePattern = "Failed to create SDL Surface of size %d x %d. Reason: %s";
		std::string message = boost::str(boost::format(messagePattern) % dimensions.x % dimensions.y % error);

		throw std::runtime_error(message);
	}

	// SDL3 does not attach a palette to indexed surfaces on its own
	const SDL_Palette * modPalette = mod ? getPalette(mod) : nullptr;
	if (modPalette)
	{
		SDL_Palette * retPalette = SDL_CreateSurfacePalette(ret);
		assert(retPalette);
		assert(retPalette->ncolors >= modPalette->ncolors);
		SDL_SetPaletteColors(retPalette, modPalette->colors, 0, modPalette->ncolors);
	}
	return ret;
}

void CSDL_Ext::blitAt(SDL_Surface * src, int x, int y, SDL_Surface * dst)
{
	CSDL_Ext::blitSurface(src, dst, Point(x, y));
}

void CSDL_Ext::blitAt(SDL_Surface * src, const Rect & pos, SDL_Surface * dst)
{
	if (src)
		blitAt(src,pos.x,pos.y,dst);
}

// Vertical flip
SDL_Surface * CSDL_Ext::verticalFlip(SDL_Surface * toRot)
{
	SDL_Surface * ret = SDL_DuplicateSurface(toRot);

	SDL_LockSurface(ret);
	SDL_LockSurface(toRot);

	const int bpp = getBytesPerPixel(ret);

	char * src = reinterpret_cast<char *>(toRot->pixels);
	char * dst = reinterpret_cast<char *>(ret->pixels);

	for(int i=0; i<ret->h; i++)
	{
		//FIXME: optimization bugged
//		if (bpp == 1)
//		{
//			// much faster for 8-bit surfaces (majority of our data)
//			std::reverse_copy(src, src + toRot->pitch, dst);
//		}
//		else
//		{
			char * srcPxl = src;
			char * dstPxl = dst + ret->w * bpp;

			for(int j=0; j<ret->w; j++)
			{
				dstPxl -= bpp;
				std::copy(srcPxl, srcPxl + bpp, dstPxl);
				srcPxl += bpp;
			}
//		}
		src += toRot->pitch;
		dst += ret->pitch;
	}
	SDL_UnlockSurface(ret);
	SDL_UnlockSurface(toRot);
	return ret;
}

// Horizontal flip
SDL_Surface * CSDL_Ext::horizontalFlip(SDL_Surface * toRot)
{
	SDL_Surface * ret = SDL_DuplicateSurface(toRot);
	SDL_LockSurface(ret);
	SDL_LockSurface(toRot);
	char * src = reinterpret_cast<char *>(toRot->pixels);
	char * dst = reinterpret_cast<char *>(ret->pixels) + ret->h * ret->pitch;

	for(int i=0; i<ret->h; i++)
	{
		dst -= ret->pitch;
		std::copy(src, src + toRot->pitch, dst);
		src += toRot->pitch;
	}
	SDL_UnlockSurface(ret);
	SDL_UnlockSurface(toRot);
	return ret;
}

SDL_Surface * CSDL_Ext::Rotate90(SDL_Surface * src)
{
	if (!src)
		return nullptr;

	const int w = src->w;
	const int h = src->h;

	SDL_Surface* dst = SDL_CreateSurface(h, w, src->format);
	if (!dst)
		return nullptr;

	SDL_LockSurface(src);
	SDL_LockSurface(dst);

	const Uint32* srcPixels = (Uint32*)src->pixels;
	Uint32*       dstPixels = (Uint32*)dst->pixels;

	const int srcPitch = src->pitch / 4;
	const int dstPitch = dst->pitch / 4;

	constexpr int B = 32; // Tile size (32 is nearly always optimal)

	tbb::parallel_for(
		tbb::blocked_range2d<int>(0, h, B, 0, w, B),
		[&](const tbb::blocked_range2d<int>& r)
		{
			const int y0 = r.rows().begin();
			const int y1 = r.rows().end();
			const int x0 = r.cols().begin();
			const int x1 = r.cols().end();

			for (int y = y0; y < y1; ++y)
			{
				const Uint32* srow = srcPixels + y * srcPitch;

				for (int x = x0; x < x1; ++x)
				{
					const int dx = h - 1 - y;
					const int dy = x;

					dstPixels[dx + dy * dstPitch] = srow[x];
				}
			}
		}
	);

	SDL_UnlockSurface(src);
	SDL_UnlockSurface(dst);

	return dst;
}

uint32_t CSDL_Ext::getPixel(SDL_Surface *surface, const int & x, const int & y, bool colorByte)
{
	int bpp = getBytesPerPixel(surface);
	/* Here p is the address to the pixel we want to retrieve */
	uint8_t *p = (uint8_t *)surface->pixels + y * surface->pitch + x * bpp;

	switch(bpp)
	{
	case 1:
		if(colorByte)
			return colorTouint32_t(getPalette(surface)->colors+(*p));
		else
			return *p;

	case 2:
		return *(uint16_t *)p;

	case 3:
			return p[0] | p[1] << 8 | p[2] << 16;

	case 4:
		return *(uint32_t *)p;

	default:
		return 0;       // shouldn't happen, but avoids warnings
	}
}

template<int bpp, bool useAlpha>
int CSDL_Ext::blit8bppAlphaTo24bppT(const SDL_Surface * src, const Rect & srcRectInput, SDL_Surface * dst, const Point & dstPointInput, [[maybe_unused]] uint8_t alpha)
{
	SDL_Rect srcRectInstance = CSDL_Ext::toSDL(srcRectInput);
	SDL_Rect dstRectInstance = CSDL_Ext::toSDL(Rect(dstPointInput, srcRectInput.dimensions()));

	SDL_Rect * srcRect =&srcRectInstance;
	SDL_Rect * dstRect =&dstRectInstance;

	/* Make sure the surfaces aren't locked */
	if ( ! src || ! dst )
	{
		SDL_SetError("blit8bppAlphaTo24bpp: passed a nullptr surface");
		return -1;
	}

	if ( (src->flags & SDL_SURFACE_LOCKED) || (dst->flags & SDL_SURFACE_LOCKED) )
	{
		SDL_SetError("Surfaces must not be locked during blit");
		return -1;
	}

	if (getBytesPerPixel(src)==1 && (bpp==3 || bpp==4 || bpp==2)) //everything's ok
	{
		SDL_Rect fulldst;
		int srcx;
		int srcy;
		int w;
		int h;

		/* If the destination rectangle is nullptr, use the entire dest surface */
		if ( dstRect == nullptr )
		{
			fulldst.x = fulldst.y = 0;
			dstRect = &fulldst;
		}

		/* clip the source rectangle to the source surface */
		if(srcRect)
		{
			int maxw;
			int maxh;

			srcx = srcRect->x;
			w = srcRect->w;
			if(srcx < 0)
			{
				w += srcx;
				dstRect->x -= srcx;
				srcx = 0;
			}
			maxw = src->w - srcx;
			if(maxw < w)
				w = maxw;

			srcy = srcRect->y;
			h = srcRect->h;
			if(srcy < 0)
			{
					h += srcy;
				dstRect->y -= srcy;
				srcy = 0;
			}
			maxh = src->h - srcy;
			if(maxh < h)
				h = maxh;

		}
		else
		{
			srcx = srcy = 0;
			w = src->w;
			h = src->h;
		}

		/* clip the destination rectangle against the clip rectangle */
		{
			SDL_Rect clipRect;
			SDL_GetSurfaceClipRect(dst, &clipRect);
			SDL_Rect *clip = &clipRect;
			int dx;
			int dy;

			dx = clip->x - dstRect->x;
			if(dx > 0)
			{
				w -= dx;
				dstRect->x += dx;
				srcx += dx;
			}
			dx = dstRect->x + w - clip->x - clip->w;
			if(dx > 0)
				w -= dx;

			dy = clip->y - dstRect->y;
			if(dy > 0)
			{
				h -= dy;
				dstRect->y += dy;
				srcy += dy;
			}
			dy = dstRect->y + h - clip->y - clip->h;
			if(dy > 0)
				h -= dy;
		}

		if(w > 0 && h > 0)
		{
			dstRect->w = w;
			dstRect->h = h;

			if(!SDL_LockSurface(dst))
				return -1; //if we cannot lock the surface

			const SDL_Color *colors = getPalette(src)->colors;
			uint8_t *colory = (uint8_t*)src->pixels + srcy*src->pitch + srcx;
			uint8_t *py = (uint8_t*)dst->pixels + dstRect->y*dst->pitch + dstRect->x*bpp;
			// the fourth byte says something only in formats that have an alpha channel
			const bool mayBeTransparent = bpp == 4 && getFormat(dst)->Amask != 0;

			for(int y=0; y<h; ++y, colory+=src->pitch, py+=dst->pitch)
			{
				uint8_t *color = colory;
				uint8_t *p = py;

				for(int x = 0; x < w; ++x)
				{
					const SDL_Color &tbc = colors[*color++]; //color to blit
					const uint8_t opacity = useAlpha ? int(alpha) * tbc.a / 255 : tbc.a;

					if(mayBeTransparent && opacity != SDL_ALPHA_OPAQUE && opacity != SDL_ALPHA_TRANSPARENT && ColorPutter<bpp>::GetAlpha(p) != SDL_ALPHA_OPAQUE)
						ColorPutter<bpp>::PutColorOnTransparent(p, tbc.r, tbc.g, tbc.b, opacity);
					else
						ColorPutter<bpp>::PutColorAlphaSwitch(p, tbc.r, tbc.g, tbc.b, opacity);

					p += bpp;
				}
			}
			SDL_UnlockSurface(dst);
		}
	}
	return 0;
}

int CSDL_Ext::blit8bppAlphaTo24bpp(const SDL_Surface * src, const Rect & srcRect, SDL_Surface * dst, const Point & dstPoint, uint8_t alpha)
{
	if (alpha == SDL_ALPHA_OPAQUE)
	{
		switch(getBytesPerPixel(dst))
		{
		case 3: return blit8bppAlphaTo24bppT<3, false>(src, srcRect, dst, dstPoint, alpha);
		case 4: return blit8bppAlphaTo24bppT<4, false>(src, srcRect, dst, dstPoint, alpha);
		}
	}
	else
	{
		switch(getBytesPerPixel(dst))
		{
			case 3: return blit8bppAlphaTo24bppT<3, true>(src, srcRect, dst, dstPoint, alpha);
			case 4: return blit8bppAlphaTo24bppT<4, true>(src, srcRect, dst, dstPoint, alpha);
		}
	}

	logGlobal->error("%d bpp is not supported!", getBitsPerPixel(dst));
	return -1;
}

uint32_t CSDL_Ext::colorTouint32_t(const SDL_Color * color)
{
	uint32_t ret = 0;
	ret+=color->a;
	ret<<=8; //*=256
	ret+=color->b;
	ret<<=8; //*=256
	ret+=color->g;
	ret<<=8; //*=256
	ret+=color->r;
	return ret;
}

static void drawLineXDashed(SDL_Surface * sur, int x1, int y1, int x2, int y2, const SDL_Color & color)
{
	double length(x2 - x1);

	for(int x = x1; x <= x2; x++)
	{
		double f = (x - x1) / length;
		int y = vstd::lerp(y1, y2, f);

		if (std::abs(x - x1) % 5 != 4)
			CSDL_Ext::putPixelWithoutRefreshIfInSurf(sur, x, y, color.r, color.g, color.b);
	}
}

static void drawLineYDashed(SDL_Surface * sur, int x1, int y1, int x2, int y2, const SDL_Color & color)
{
	double length(y2 - y1);

	for(int y = y1; y <= y2; y++)
	{
		double f = (y - y1) / length;
		int x = vstd::lerp(x1, x2, f);

		if (std::abs(y - y1) % 5 != 4)
			CSDL_Ext::putPixelWithoutRefreshIfInSurf(sur, x, y, color.r, color.g, color.b);
	}
}

static void drawLineX(SDL_Surface * sur, int x1, int y1, int x2, int y2, const SDL_Color & color1, const SDL_Color & color2)
{
	SDL_Rect clip;
	SDL_GetSurfaceClipRect(sur, &clip);
	double length(x2 - x1);
	for(int x = x1; x <= x2; x++)
	{
		double f = (x - x1) / length;
		int y = vstd::lerp(y1, y2, f);

		uint8_t r = vstd::lerp(color1.r, color2.r, f);
		uint8_t g = vstd::lerp(color1.g, color2.g, f);
		uint8_t b = vstd::lerp(color1.b, color2.b, f);
		uint8_t a = vstd::lerp(color1.a, color2.a, f);

		if (x >= clip.x && x < clip.x + clip.w && y >= clip.y && y < clip.y + clip.h)
		{
			uint8_t *p = CSDL_Ext::getPxPtr(sur, x, y);
			ColorPutter<4>::PutColor(p, r,g,b,a);
		}
	}
}

static void drawLineY(SDL_Surface * sur, int x1, int y1, int x2, int y2, const SDL_Color & color1, const SDL_Color & color2)
{
	SDL_Rect clip;
	SDL_GetSurfaceClipRect(sur, &clip);
	double length(y2 - y1);
	for(int y = y1; y <= y2; y++)
	{
		double f = (y - y1) / length;
		int x = vstd::lerp(x1, x2, f);

		uint8_t r = vstd::lerp(color1.r, color2.r, f);
		uint8_t g = vstd::lerp(color1.g, color2.g, f);
		uint8_t b = vstd::lerp(color1.b, color2.b, f);
		uint8_t a = vstd::lerp(color1.a, color2.a, f);

		if (x >= clip.x && x < clip.x + clip.w && y >= clip.y && y < clip.y + clip.h)
		{
			uint8_t *p = CSDL_Ext::getPxPtr(sur, x, y);
			ColorPutter<4>::PutColor(p, r,g,b,a);
		}
	}
}

void CSDL_Ext::drawLine(SDL_Surface * sur, const Point & from, const Point & dest, const SDL_Color & color1, const SDL_Color & color2, int thickness)
{
	//FIXME: duplicated code with drawLineDashed
	int width = std::abs(from.x - dest.x);
	int height = std::abs(from.y - dest.y);

	if(width == 0 && height == 0)
	{
		uint8_t * p = CSDL_Ext::getPxPtr(sur, from.x, from.y);
		ColorPutter<4>::PutColorAlpha(p, color1);
		return;
	}

	for(int i = 0; i < thickness; ++i)
	{
		if(width > height)
		{
			if(from.x < dest.x)
				drawLineX(sur, from.x, from.y + i, dest.x, dest.y + i, color1, color2);
			else
				drawLineX(sur, dest.x, dest.y + i, from.x, from.y + i, color2, color1);
		}
		else
		{
			if(from.y < dest.y)
				drawLineY(sur, from.x + i, from.y, dest.x + i, dest.y, color1, color2);
			else
				drawLineY(sur, dest.x + i, dest.y, from.x + i, from.y, color2, color1);
		}
	}
}

void CSDL_Ext::drawLineDashed(SDL_Surface * sur, const Point & from, const Point & dest, const SDL_Color & color)
{
	//FIXME: duplicated code with drawLine
	int width  = std::abs(from.x - dest.x);
	int height = std::abs(from.y - dest.y);

	if ( width == 0 && height == 0)
	{
		CSDL_Ext::putPixelWithoutRefreshIfInSurf(sur, from.x, from.y, color.r, color.g, color.b);
		return;
	}

	if (width > height)
	{
		if ( from.x < dest.x)
			drawLineXDashed(sur, from.x, from.y, dest.x, dest.y, color);
		else
			drawLineXDashed(sur, dest.x, dest.y, from.x, from.y, color);
	}
	else
	{
		if ( from.y < dest.y)
			drawLineYDashed(sur, from.x, from.y, dest.x, dest.y, color);
		else
			drawLineYDashed(sur, dest.x, dest.y, from.x, from.y, color);
	}
}

void CSDL_Ext::drawBorder(SDL_Surface * sur, int x, int y, int w, int h, const SDL_Color &color, int depth)
{
	depth = std::max(1, depth);
	for(int depthIterator = 0; depthIterator < depth; depthIterator++)
	{
		for(int i = 0; i < w; i++)
		{
			CSDL_Ext::putPixelWithoutRefreshIfInSurf(sur,x+i,y+depthIterator,color.r,color.g,color.b);
			CSDL_Ext::putPixelWithoutRefreshIfInSurf(sur,x+i,y+h-1-depthIterator,color.r,color.g,color.b);
		}
		for(int i = 0; i < h; i++)
		{
			CSDL_Ext::putPixelWithoutRefreshIfInSurf(sur,x+depthIterator,y+i,color.r,color.g,color.b);
			CSDL_Ext::putPixelWithoutRefreshIfInSurf(sur,x+w-1-depthIterator,y+i,color.r,color.g,color.b);
		}
	}
}

void CSDL_Ext::drawBorder( SDL_Surface * sur, const Rect &r, const SDL_Color &color, int depth)
{
	drawBorder(sur, r.x, r.y, r.w, r.h, color, depth);
}

uint8_t * CSDL_Ext::getPxPtr(const SDL_Surface * const &srf, const int x, const int y)
{
	return (uint8_t *)srf->pixels + y * srf->pitch + x * getBytesPerPixel(srf);
}

void CSDL_Ext::putPixelWithoutRefresh(SDL_Surface *ekran, const int & x, const int & y, const uint8_t & R, const uint8_t & G, const uint8_t & B, uint8_t A)
{
	uint8_t *p = getPxPtr(ekran, x, y);

	switch(getBytesPerPixel(ekran))
	{
	case 3:
		ColorPutter<3>::PutColor(p, R, G, B);
		Channels::px<3>::a.set(p, A); break;
	case 4:
		ColorPutter<4>::PutColor(p, R, G, B);
		Channels::px<4>::a.set(p, A); break;
	}
}

void CSDL_Ext::putPixelWithoutRefreshIfInSurf(SDL_Surface *ekran, const int & x, const int & y, const uint8_t & R, const uint8_t & G, const uint8_t & B, uint8_t A)
{
	SDL_Rect rect;
	SDL_GetSurfaceClipRect(ekran, &rect);

	if(x >= rect.x  &&  x < rect.w + rect.x
	&& y >= rect.y  &&  y < rect.h + rect.y)
		CSDL_Ext::putPixelWithoutRefresh(ekran, x, y, R, G, B, A);
}

template<typename Functor>
void loopOverPixel(SDL_Surface * surf, const Rect & rect, Functor functor)
{
	uint8_t * pixels = static_cast<uint8_t*>(surf->pixels);
	const int bytesPerPixel = CSDL_Ext::getBytesPerPixel(surf);

	tbb::parallel_for(tbb::blocked_range<size_t>(rect.top(), rect.bottom()), [&](const tbb::blocked_range<size_t>& r)
	{
		for(int yp = r.begin(); yp != r.end(); ++yp)
		{
			uint8_t * pixel_from = pixels + yp * surf->pitch + rect.left() * bytesPerPixel;
			uint8_t * pixel_dest = pixels + yp * surf->pitch + rect.right() * bytesPerPixel;

			for (uint8_t * pixel = pixel_from; pixel < pixel_dest; pixel += bytesPerPixel)
			{
				int r = Channels::px<4>::r.get(pixel);
				int g = Channels::px<4>::g.get(pixel);
				int b = Channels::px<4>::b.get(pixel);

				functor(r, g, b);

				Channels::px<4>::r.set(pixel, r);
				Channels::px<4>::g.set(pixel, g);
				Channels::px<4>::b.set(pixel, b);
			}
		}
	});
}

void CSDL_Ext::convertToGrayscale(SDL_Surface * surf, const Rect & rect )
{
	loopOverPixel(surf, rect, [](int &r, int &g, int &b){
		int gray = static_cast<int>(0.299 * r + 0.587 * g + 0.114 * b);
		r = gray;
		g = gray;
		b = gray;
	});
}

void CSDL_Ext::applyRememberedLandTone(SDL_Surface * surf, const Rect & rect, const SDL_Surface * mask, const Point & maskOrigin)
{
	// A single map tile at a time: too little work to be worth spreading over threads.
	const Point size(std::min({rect.w, surf->w - rect.x, mask->w - maskOrigin.x}), std::min({rect.h, surf->h - rect.y, mask->h - maskOrigin.y}));
	assert(getBytesPerPixel(surf) == 4 && getBytesPerPixel(mask) == 4);

	for(int y = 0; y < size.y; ++y)
	{
		uint8_t * pixel = getPxPtr(surf, rect.x, rect.y + y);
		const uint8_t * strength = static_cast<const uint8_t *>(mask->pixels) + (maskOrigin.y + y) * mask->pitch + maskOrigin.x * 4;

		for(int x = 0; x < size.x; ++x, pixel += 4, strength += 4)
		{
			const int alpha = Channels::px<4>::a.get(strength);
			if(alpha == 0)
				continue;
			const ColorRGBA color(Channels::px<4>::r.get(pixel), Channels::px<4>::g.get(pixel), Channels::px<4>::b.get(pixel));
			// Most tiles have the full tone everywhere, which needs no blending.
			const ColorRGBA toned = alpha == 255 ? rememberedLandTone::apply(color) : rememberedLandTone::apply(color, alpha);
			Channels::px<4>::r.set(pixel, toned.r);
			Channels::px<4>::g.set(pixel, toned.g);
			Channels::px<4>::b.set(pixel, toned.b);
		}
	}
}

void CSDL_Ext::convertToH2Scheme(SDL_Surface * surf, const Rect & rect )
{
	loopOverPixel(surf, rect, [](int &r, int &g, int &b){
		double gray = 0.3 * r + 0.59 * g + 0.11 * b;
		double factor = 2.0;

		//fast approximation instead of colorspace conversion
		r = static_cast<int>(gray + (r - gray) * factor);
		g = static_cast<int>(gray + (g - gray) * factor);
		b = static_cast<int>(gray + (b - gray) * factor);

		r = std::clamp(r, 0, 255);
		g = std::clamp(g, 0, 255);
		b = std::clamp(b, 0, 255);
	});
}

void CSDL_Ext::blitSurface(SDL_Surface * src, const Rect & srcRectInput, SDL_Surface * dst, const Point & dstPoint)
{
	SDL_Rect srcRect = CSDL_Ext::toSDL(srcRectInput);
	SDL_Rect dstRect = CSDL_Ext::toSDL(Rect(dstPoint, srcRectInput.dimensions()));

	if (!SDL_BlitSurface(src, &srcRect, dst, &dstRect))
		logGlobal->error("SDL_BlitSurface failed! %s", SDL_GetError());
}

void CSDL_Ext::blitSurface(SDL_Surface * src, SDL_Surface * dst, const Point & dest)
{
	Rect allSurface( Point(0,0), Point(src->w, src->h));

	blitSurface(src, allSurface, dst, dest);
}

void CSDL_Ext::fillSurface( SDL_Surface *dst, const SDL_Color & color )
{
	Rect allSurface( Point(0,0), Point(dst->w, dst->h));

	fillRect(dst, allSurface, color);
}

void CSDL_Ext::fillRect( SDL_Surface *dst, const Rect & dstrect, const SDL_Color & color)
{
	SDL_Rect newRect = CSDL_Ext::toSDL(dstrect);

	uint32_t sdlColor = mapColor(dst, color);
	SDL_FillSurfaceRect(dst, &newRect, sdlColor);
}

void CSDL_Ext::fillRectBlended( SDL_Surface *dst, const Rect & dstrect, const SDL_Color & color)
{
	SDL_Rect newRect = CSDL_Ext::toSDL(dstrect);
	uint32_t sdlColor = mapColor(dst, color);

	SDL_Surface * tmp = SDL_CreateSurface(newRect.w, newRect.h, dst->format);
	SDL_FillSurfaceRect(tmp, nullptr, sdlColor);
	SDL_BlitSurface(tmp, nullptr, dst, &newRect);
	SDL_DestroySurface(tmp);
}

void CSDL_Ext::setColorKey(SDL_Surface * surface, SDL_Color color)
{
	uint32_t key = mapColor(surface,color);
	SDL_SetSurfaceColorKey(surface, true, key);
}

void CSDL_Ext::setDefaultColorKey(SDL_Surface * surface)
{
	setColorKey(surface, toSDL(Colors::DEFAULT_KEY_COLOR));
}

void CSDL_Ext::setDefaultColorKeyPresize(SDL_Surface * surface)
{
	uint32_t key = mapColor(surface, toSDL(Colors::DEFAULT_KEY_COLOR));
	auto & color = getPalette(surface)->colors[key];

	// set color key only if exactly such color was found
	if (color.r == Colors::DEFAULT_KEY_COLOR.r && color.g == Colors::DEFAULT_KEY_COLOR.g && color.b == Colors::DEFAULT_KEY_COLOR.b)
	{
		SDL_SetSurfaceColorKey(surface, true, key);
		color.a = SDL_ALPHA_TRANSPARENT;
	}
}

void CSDL_Ext::setClipRect(SDL_Surface * src, const Rect & other)
{
	SDL_Rect rect = CSDL_Ext::toSDL(other);

	SDL_SetSurfaceClipRect(src, &rect);
}

void CSDL_Ext::getClipRect(SDL_Surface * src, Rect & other)
{
	SDL_Rect rect;

	SDL_GetSurfaceClipRect(src, &rect);

	other = CSDL_Ext::fromSDL(rect);
}

SDL_Surface* CSDL_Ext::drawOutline(SDL_Surface* sourceSurface, const SDL_Color& color, int thickness, uint8_t alphaThreshold)
{
	if(thickness < 1 || !sourceSurface || sourceSurface->w <= 0 || sourceSurface->h <= 0)
		return nullptr;

	const int width = sourceSurface->w;
	const int height = sourceSurface->h;
	std::vector<Uint8> alphaPlane(static_cast<size_t>(width) * height);
	SDL_Surface* destSurface = newSurface(Point(sourceSurface->w, sourceSurface->h));
	const bool sourceLock = SDL_MUSTLOCK(sourceSurface);
	const bool destLock = SDL_MUSTLOCK(destSurface);
	bool sourceLocked = false;
	bool destLocked = false;
	try
	{
		if(sourceLock && !(sourceLocked = SDL_LockSurface(sourceSurface)))
			throw std::runtime_error("Cannot lock outline source");
		if(destLock && !(destLocked = SDL_LockSurface(destSurface)))
			throw std::runtime_error("Cannot lock outline destination");
		const auto * format = getFormat(sourceSurface);
		const auto * palette = getPalette(sourceSurface);
		const int bytes = format ? format->bytes_per_pixel : 0;
		const bool packed = format && bytes >= 1 && bytes <= 4
			&& (!SDL_ISPIXELFORMAT_INDEXED(sourceSurface->format) || sourceSurface->format == SDL_PIXELFORMAT_INDEX8)
			&& !SDL_ISPIXELFORMAT_FOURCC(sourceSurface->format) && !SDL_ISPIXELFORMAT_FLOAT(sourceSurface->format);
		const bool byteAlpha = packed && !palette && format->Abits == 8 && format->Ashift % 8 == 0;
		std::array<Uint8, 256> paletteAlpha{};
		if(sourceSurface->format == SDL_PIXELFORMAT_INDEX8 && palette)
			for(int i = 0; i < std::min<int>(palette->ncolors, paletteAlpha.size()); ++i)
				SDL_GetRGBA(static_cast<Uint32>(i), format, palette, nullptr, nullptr, nullptr, &paletteAlpha[i]);
		int left = width, top = height, right = -1, bottom = -1;
		for(int y = 0; y < height; ++y)
		{
			const auto * row = static_cast<const Uint8 *>(sourceSurface->pixels) + static_cast<size_t>(y) * sourceSurface->pitch;
			for(int x = 0; x < width; ++x)
			{
				Uint8 alpha = 0;
				if(byteAlpha)
				{
#if SDL_BYTEORDER == SDL_BIG_ENDIAN
					alpha = row[x * bytes + bytes - 1 - format->Ashift / 8];
#else
					alpha = row[x * bytes + format->Ashift / 8];
#endif
				}
				else if(sourceSurface->format == SDL_PIXELFORMAT_INDEX8 && palette)
				{
					if(row[x] < palette->ncolors)
						alpha = paletteAlpha[row[x]];
					else
						SDL_GetRGBA(row[x], format, palette, nullptr, nullptr, nullptr, &alpha);
				}
				else if(packed)
				{
					Uint32 pixel = 0;
					if(bytes == 3)
					{
#if SDL_BYTEORDER == SDL_BIG_ENDIAN
						pixel = (Uint32(row[x * 3]) << 16) | (Uint32(row[x * 3 + 1]) << 8) | row[x * 3 + 2];
#else
						pixel = row[x * 3] | (Uint32(row[x * 3 + 1]) << 8) | (Uint32(row[x * 3 + 2]) << 16);
#endif
					}
					else if(bytes == 2)
					{
						Uint16 value;
						std::memcpy(&value, row + x * bytes, sizeof(value));
						pixel = value;
					}
					else if(bytes == 1)
						pixel = row[x];
					else
						std::memcpy(&pixel, row + x * bytes, bytes);
					SDL_GetRGBA(pixel, format, palette, nullptr, nullptr, nullptr, &alpha);
				}
				else if(!SDL_ReadSurfacePixel(sourceSurface, x, y, nullptr, nullptr, nullptr, &alpha))
					throw std::runtime_error("Cannot sample outline source");
				alphaPlane[static_cast<size_t>(y) * width + x] = alpha;
				if(alphaThreshold == 0 ? alpha != 0 : alpha >= alphaThreshold)
				{
					left = std::min(left, x); top = std::min(top, y);
					right = std::max(right, x); bottom = std::max(bottom, y);
				}
			}
		}
		const auto getAlpha = [&](int x, int y) -> Uint8
		{
			return x < 0 || x >= width || y < 0 || y >= height ? 0 : alphaPlane[static_cast<size_t>(y) * width + x];
		};
		std::array<Uint32, 256> colors{};
		const auto * destFormat = getFormat(destSurface);
		for(size_t i = 1; i < colors.size(); ++i)
			colors[i] = SDL_MapRGBA(destFormat, nullptr, color.r, color.g, color.b, static_cast<Uint8>(i));
		// Keep the original full canvas; only padding beyond the exact influence
		// radius is omitted. Widen arithmetic before expanding occupied bounds.
		if(right >= left)
		{
			const int xBegin = static_cast<int>(std::max<int64_t>(0, int64_t(left) - thickness));
			const int xEnd = static_cast<int>(std::min<int64_t>(width, int64_t(right) + thickness + 1));
			const int yBegin = static_cast<int>(std::max<int64_t>(0, int64_t(top) - thickness));
			const int yEnd = static_cast<int>(std::min<int64_t>(height, int64_t(bottom) + thickness + 1));
			tbb::parallel_for(tbb::blocked_range<int>(yBegin, yEnd), [&](const tbb::blocked_range<int> & r)
			{
				for(int y = r.begin(); y != r.end(); ++y)
					for(int x = xBegin; x < xEnd; ++x)
					{
						const Uint8 alpha = outlineMask::pixelAlpha(x, y, width, height, thickness, alphaThreshold, color.a, getAlpha);
						if(alpha > 0)
							std::memcpy(static_cast<Uint8 *>(destSurface->pixels) + static_cast<size_t>(y) * destSurface->pitch + x * sizeof(Uint32), &colors[alpha], sizeof(Uint32));
					}
			});
		}
	}
	catch(...)
	{
		if(sourceLocked) SDL_UnlockSurface(sourceSurface);
		if(destLocked) SDL_UnlockSurface(destSurface);
		SDL_DestroySurface(destSurface);
		throw;
	}
	if(sourceLocked) SDL_UnlockSurface(sourceSurface);
	if(destLocked) SDL_UnlockSurface(destSurface);
	return destSurface;
}

void applyAffineTransform(SDL_Surface* src, SDL_Surface* dst, double a, double b, double c, double d, double tx, double ty)
{
	// Check if the transform is purely scaling (and optionally translation)
	bool isPureScaling = vstd::isAlmostZero(b) && vstd::isAlmostZero(c);

	if (isPureScaling)
	{
		// Calculate target dimensions
		int scaledW = static_cast<int>(src->w * a);
		int scaledH = static_cast<int>(src->h * d);

		SDL_Rect srcRect = { 0, 0, src->w, src->h };
		SDL_Rect dstRect = { static_cast<int>(tx), static_cast<int>(ty), scaledW, scaledH };

		// Convert surfaces to same format if needed
		if (src->format != dst->format)
		{
			SDL_Surface* converted = SDL_ConvertSurface(src, dst->format);
			if (!converted)
				throw std::runtime_error("SDL_ConvertSurface failed!");

			SDL_BlitSurfaceScaled(converted, &srcRect, dst, &dstRect, SDL_SCALEMODE_NEAREST);
			SDL_DestroySurface(converted);
		}
		else
			SDL_BlitSurfaceScaled(src, &srcRect, dst, &dstRect, SDL_SCALEMODE_NEAREST);

		return;
	}

	// Lock surfaces for direct pixel access
	if (SDL_MUSTLOCK(src)) SDL_LockSurface(src);
	if (SDL_MUSTLOCK(dst)) SDL_LockSurface(dst);

	// Calculate inverse matrix M_inv for mapping dst -> src
	double det = a * d - b * c;
	if (vstd::isAlmostZero(det))
		throw std::runtime_error("Singular transform matrix!");
	double invDet = 1.0 / det;
	double ia =  d * invDet;
	double ib = -b * invDet;
	double ic = -c * invDet;
	double id =  a * invDet;

	auto srcPixels = (Uint32*)src->pixels;
	auto dstPixels = (Uint32*)dst->pixels;

	tbb::parallel_for(tbb::blocked_range<size_t>(0, dst->h), [&](const tbb::blocked_range<size_t>& r)
	{
		// For each pixel in the destination image
		for(int y = r.begin(); y != r.end(); ++y)
		{
			for(int x = 0; x < dst->w; x++)
			{
				// Map destination pixel (x,y) back to source coordinates (srcX, srcY)
				double srcX = ia * (x - tx) + ib * (y - ty);
				double srcY = ic * (x - tx) + id * (y - ty);

				// Nearest neighbor sampling (can be improved to bilinear)
				auto srcXi = static_cast<int>(round(srcX));
				auto srcYi = static_cast<int>(round(srcY));

				// Check bounds
				if (srcXi >= 0 && srcXi < src->w && srcYi >= 0 && srcYi < src->h)
				{
					Uint32 pixel = srcPixels[srcYi * src->w + srcXi];
					dstPixels[y * dst->w + x] = pixel;
				}
				else
					dstPixels[y * dst->w + x] = 0x00000000;  // transparent black
			}
		}
	});

	if (SDL_MUSTLOCK(src)) SDL_UnlockSurface(src);
	if (SDL_MUSTLOCK(dst)) SDL_UnlockSurface(dst);
}

int getLowestNonTransparentY(SDL_Surface* surface)
{
	if (SDL_MUSTLOCK(surface)) SDL_LockSurface(surface);

	const int w = surface->w;
	const int h = surface->h;
	const int bpp = CSDL_Ext::getBytesPerPixel(surface);
	auto pixels = static_cast<Uint8*>(surface->pixels);

	// Use parallel_reduce to find the max y with non-transparent pixel
	int lowestY = tbb::parallel_reduce(
		tbb::blocked_range<int>(0, h),
		-1,  // initial lowestY = -1 (fully transparent)
		[&](const tbb::blocked_range<int>& r, int localMaxY) -> int
		{
			for (int y = r.begin(); y != r.end(); ++y)
			{
				Uint8* row = pixels + y * surface->pitch;
				for (int x = 0; x < w; ++x)
				{
					Uint32 pixel = *(Uint32*)(row + x * bpp);
					Uint8 a = (pixel >> 24) & 0xFF; // Fast path for ARGB8888
					if (a > 0)
					{
						localMaxY = std::max(localMaxY, y);
						break; // no need to scan rest of row
					}
				}
			}
			return localMaxY;
		},
		[](int a, int b) -> int
		{
			return std::max(a, b);
		}
	);

	if (SDL_MUSTLOCK(surface)) SDL_UnlockSurface(surface);
	return lowestY;
}

void fillAlphaPixelWithRGBA(SDL_Surface* surface, Uint8 r, Uint8 g, Uint8 b, Uint8 a)
{
	if (SDL_MUSTLOCK(surface)) SDL_LockSurface(surface);

	auto pixels = (Uint32*)surface->pixels;
	int pixelCount = surface->w * surface->h;

	tbb::parallel_for(tbb::blocked_range<size_t>(0, pixelCount), [&](const tbb::blocked_range<size_t>& range)
	{
		for(int i = range.begin(); i != range.end(); ++i)
		{
			Uint8 pa = CSDL_Ext::getColor(surface, pixels[i]).a;

			Uint32 newPixel = CSDL_Ext::mapColor(surface, { r, g, b, a });
			if(pa < 128)
				newPixel = CSDL_Ext::mapColor(surface, { 0, 0, 0, 0 });

			pixels[i] = newPixel;
		}
	});

	if (SDL_MUSTLOCK(surface)) SDL_UnlockSurface(surface);
}

void boxBlur(SDL_Surface* surface)
{
	if (SDL_MUSTLOCK(surface)) SDL_LockSurface(surface);

	int width = surface->w;
	int height = surface->h;
	int pixelCount = width * height;

	Uint32* pixels = static_cast<Uint32*>(surface->pixels);
	std::vector<Uint32> temp(pixelCount);

	tbb::parallel_for(0, height, [&](int y)
	{
		for (int x = 0; x < width; ++x)
		{
			int sumR = 0;
			int sumG = 0;
			int sumB = 0;
			int sumA = 0;
			int count = 0;

			for (int ky = -1; ky <= 1; ++ky)
			{
				int ny = std::clamp(y + ky, 0, height - 1);
				for (int kx = -1; kx <= 1; ++kx)
				{
					int nx = std::clamp(x + kx, 0, width - 1);
					Uint32 pixel = pixels[ny * width + nx];

					sumA += (pixel >> 24) & 0xFF;
					sumR += (pixel >> 16) & 0xFF;
					sumG += (pixel >> 8)  & 0xFF;
					sumB += (pixel >> 0)  & 0xFF;
					++count;
				}
			}

			Uint8 a = sumA / count;
			Uint8 r = sumR / count;
			Uint8 g = sumG / count;
			Uint8 b = sumB / count;
			temp[y * width + x] = (a << 24) | (r << 16) | (g << 8) | b;
		}
	});

	std::copy(temp.begin(), temp.end(), pixels);

	if (SDL_MUSTLOCK(surface)) SDL_UnlockSurface(surface);
}

SDL_Surface * CSDL_Ext::drawShadow(SDL_Surface * sourceSurface, bool doSheer)
{
	SDL_Surface *destSurface = newSurface(Point(sourceSurface->w, sourceSurface->h));

	double shearX = doSheer ? 0.5 : 0.0;
	double scaleY = doSheer ? 0.5 : 0.25;

	int lowestSource = getLowestNonTransparentY(sourceSurface);
	int lowestTransformed = lowestSource * scaleY;

	// Parameters for applyAffineTransform
	double a = 1.0;
	double b = shearX;
	double c = 0.0;
	double d = scaleY;
	double tx = -shearX * lowestSource;
	double ty = lowestSource - lowestTransformed;

	applyAffineTransform(sourceSurface, destSurface, a, b, c, d, tx, ty);
	fillAlphaPixelWithRGBA(destSurface, 0, 0, 0, 128);
	boxBlur(destSurface);

	return destSurface;
}

void CSDL_Ext::adjustBrightness(SDL_Surface* surface, float factor)
{
    if (!surface || getBytesPerPixel(surface) != 4)
        return;

    SDL_LockSurface(surface);

    for (int y = 0; y < surface->h; y++)
    {
        auto* row = reinterpret_cast<Uint32*>(static_cast<Uint8*>(surface->pixels) + y * surface->pitch);

        for (int x = 0; x < surface->w; x++)
        {
            SDL_Color color = getColor(surface, row[x]);

            color.r = std::min(255, static_cast<int>(color.r * factor));
            color.g = std::min(255, static_cast<int>(color.g * factor));
            color.b = std::min(255, static_cast<int>(color.b * factor));

            row[x] = mapColor(surface, color);
        }
    }

    SDL_UnlockSurface(surface);
}

void CSDL_Ext::cleanupThreadLocalStorage()
{
	SDL_CleanupTLS();
}

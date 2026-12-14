/*
 * Copyright (C) 2002,2003,2004,2005 Daniel Heck
 * Copyright (C) 2022 Andreas Lochmann
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 *
 */
#include "ecl_video.hh"
#include "ecl_error.hh"
#include "ecl_sdl.hh"
#include "ecl_util.hh"

#include <SDL3_image/SDL_image.h>

#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <memory>
#include <cstdio>

namespace {

/* Line and anti-aliased line drawing adapted directly from SDL_gfxPrimitives
   (originally by Andreas Schiffler, LGPL). */

constexpr int CLIP_LEFT_EDGE   = 0x1;
constexpr int CLIP_RIGHT_EDGE  = 0x2;
constexpr int CLIP_BOTTOM_EDGE = 0x4;
constexpr int CLIP_TOP_EDGE    = 0x8;

inline SDL_Rect getSurfaceClip(SDL_Surface *s) {
    SDL_Rect r = {0, 0, s ? s->w : 0, s ? s->h : 0};
    if (s)
        SDL_GetSurfaceClipRect(s, &r);
    return r;
}

int putPixelAlpha(SDL_Surface *surface, Sint16 x, Sint16 y, Uint32 color, Uint8 alpha) {
    const SDL_PixelFormatDetails *fmt = SDL_GetPixelFormatDetails(surface->format);
    Uint32 Rmask = fmt->Rmask, Gmask = fmt->Gmask, Bmask = fmt->Bmask, Amask = fmt->Amask;
    Uint32 R, G, B, A = 0;
    SDL_Rect clip = getSurfaceClip(surface);

    if (x >= clip.x && x < clip.x + clip.w && y >= clip.y && y < clip.y + clip.h) {
        switch (fmt->bytes_per_pixel) {
        case 1: {
            if (alpha == 255) {
                *((Uint8 *)surface->pixels + y * surface->pitch + x) = static_cast<Uint8>(color);
            } else {
                Uint8 *pixel = (Uint8 *)surface->pixels + y * surface->pitch + x;
                SDL_Palette *pal = SDL_GetSurfacePalette(surface);
                if (pal) {
                    Uint8 dR = pal->colors[*pixel].r;
                    Uint8 dG = pal->colors[*pixel].g;
                    Uint8 dB = pal->colors[*pixel].b;
                    Uint8 sR = pal->colors[color].r;
                    Uint8 sG = pal->colors[color].g;
                    Uint8 sB = pal->colors[color].b;
                    dR = static_cast<Uint8>(dR + (((sR - dR) * alpha) >> 8));
                    dG = static_cast<Uint8>(dG + (((sG - dG) * alpha) >> 8));
                    dB = static_cast<Uint8>(dB + (((sB - dB) * alpha) >> 8));
                    *pixel = static_cast<Uint8>(SDL_MapRGB(fmt, pal, dR, dG, dB));
                }
            }
            break;
        }
        case 2: {
            Uint16 *pixel = (Uint16 *)surface->pixels + y * surface->pitch / 2 + x;
            if (alpha == 255) {
                *pixel = static_cast<Uint16>(color);
            } else {
                Uint32 dc = *pixel;
                R = ((dc & Rmask) + ((((color & Rmask) - (dc & Rmask)) * alpha) >> 8)) & Rmask;
                G = ((dc & Gmask) + ((((color & Gmask) - (dc & Gmask)) * alpha) >> 8)) & Gmask;
                B = ((dc & Bmask) + ((((color & Bmask) - (dc & Bmask)) * alpha) >> 8)) & Bmask;
                if (Amask)
                    A = ((dc & Amask) + ((((color & Amask) - (dc & Amask)) * alpha) >> 8)) & Amask;
                *pixel = static_cast<Uint16>(R | G | B | A);
            }
            break;
        }
        case 3: {
            Uint8 *pix = (Uint8 *)surface->pixels + y * surface->pitch + x * 3;
            Uint8 rshift8 = fmt->Rshift / 8;
            Uint8 gshift8 = fmt->Gshift / 8;
            Uint8 bshift8 = fmt->Bshift / 8;
            Uint8 ashift8 = fmt->Ashift / 8;
            if (alpha == 255) {
                *(pix + rshift8) = static_cast<Uint8>(color >> fmt->Rshift);
                *(pix + gshift8) = static_cast<Uint8>(color >> fmt->Gshift);
                *(pix + bshift8) = static_cast<Uint8>(color >> fmt->Bshift);
                *(pix + ashift8) = static_cast<Uint8>(color >> fmt->Ashift);
            } else {
                Uint8 dR = *(pix + rshift8);
                Uint8 dG = *(pix + gshift8);
                Uint8 dB = *(pix + bshift8);
                Uint8 dA = *(pix + ashift8);
                Uint8 sR = (color >> fmt->Rshift) & 0xff;
                Uint8 sG = (color >> fmt->Gshift) & 0xff;
                Uint8 sB = (color >> fmt->Bshift) & 0xff;
                Uint8 sA = (color >> fmt->Ashift) & 0xff;
                *(pix + rshift8) = static_cast<Uint8>(dR + (((sR - dR) * alpha) >> 8));
                *(pix + gshift8) = static_cast<Uint8>(dG + (((sG - dG) * alpha) >> 8));
                *(pix + bshift8) = static_cast<Uint8>(dB + (((sB - dB) * alpha) >> 8));
                *(pix + ashift8) = static_cast<Uint8>(dA + (((sA - dA) * alpha) >> 8));
            }
            break;
        }
        case 4: {
            Uint32 *pixel = (Uint32 *)surface->pixels + y * surface->pitch / 4 + x;
            if (alpha == 255) {
                *pixel = color;
            } else {
                Uint32 dc = *pixel;
                R = ((dc & Rmask) + ((((color & Rmask) - (dc & Rmask)) * alpha) >> 8)) & Rmask;
                G = ((dc & Gmask) + ((((color & Gmask) - (dc & Gmask)) * alpha) >> 8)) & Gmask;
                B = ((dc & Bmask) + ((((color & Bmask) - (dc & Bmask)) * alpha) >> 8)) & Bmask;
                if (Amask)
                    A = ((dc & Amask) + ((((color & Amask) - (dc & Amask)) * alpha) >> 8)) & Amask;
                *pixel = R | G | B | A;
            }
            break;
        }
        }
    }
    return 0;
}

int pixelColorNolock(SDL_Surface *dst, Sint16 x, Sint16 y, Uint32 color) {
    Uint8 alpha = color & 0x000000ff;
    Uint32 mcolor = SDL_MapRGBA(SDL_GetPixelFormatDetails(dst->format), nullptr,
                                (color & 0xff000000) >> 24, (color & 0x00ff0000) >> 16,
                                (color & 0x0000ff00) >> 8, alpha);
    return putPixelAlpha(dst, x, y, mcolor, alpha);
}

int pixelColor(SDL_Surface *dst, Sint16 x, Sint16 y, Uint32 color) {
    if (SDL_MUSTLOCK(dst) && !SDL_LockSurface(dst))
        return -1;
    int result = pixelColorNolock(dst, x, y, color);
    if (SDL_MUSTLOCK(dst))
        SDL_UnlockSurface(dst);
    return result;
}

int pixelColorWeightNolock(SDL_Surface *dst, Sint16 x, Sint16 y, Uint32 color, Uint32 weight) {
    Uint32 a = ((color & 0x000000ffU) * weight) >> 8;
    return pixelColorNolock(dst, x, y, (color & 0xffffff00U) | a);
}

int hlineColor(SDL_Surface *dst, Sint16 x1, Sint16 x2, Sint16 y, Uint32 color) {
    SDL_Rect clip = getSurfaceClip(dst);
    Sint16 left = clip.x;
    Sint16 right = clip.x + clip.w - 1;
    Sint16 top = clip.y;
    Sint16 bottom = clip.y + clip.h - 1;

    if (x1 > x2)
        std::swap(x1, x2);
    if (x1 > right || x2 < left || y < top || y > bottom)
        return 0;
    if (x1 < left) x1 = left;
    if (x2 > right) x2 = right;
    Sint16 w = x2 - x1;
    if (w < 0)
        return 0;

    if (SDL_MUSTLOCK(dst) && !SDL_LockSurface(dst))
        return -1;

    if ((color & 255) == 255) {
        const SDL_PixelFormatDetails *fmt = SDL_GetPixelFormatDetails(dst->format);
        Uint32 mapped = SDL_MapRGBA(fmt, nullptr, (color >> 24) & 0xff, (color >> 16) & 0xff,
                                    (color >> 8) & 0xff, 255);
        int bpp = fmt->bytes_per_pixel;
        Uint8 *pixel = static_cast<Uint8 *>(dst->pixels) + bpp * x1 + dst->pitch * y;
        for (int i = 0; i <= w; ++i, pixel += bpp) {
            switch (bpp) {
            case 1: *pixel = static_cast<Uint8>(mapped); break;
            case 2: *reinterpret_cast<Uint16 *>(pixel) = static_cast<Uint16>(mapped); break;
            case 3:
                if (SDL_BYTEORDER == SDL_BIG_ENDIAN) {
                    pixel[0] = (mapped >> 16) & 0xff;
                    pixel[1] = (mapped >> 8) & 0xff;
                    pixel[2] = mapped & 0xff;
                } else {
                    pixel[0] = mapped & 0xff;
                    pixel[1] = (mapped >> 8) & 0xff;
                    pixel[2] = (mapped >> 16) & 0xff;
                }
                break;
            default: *reinterpret_cast<Uint32 *>(pixel) = mapped; break;
            }
        }
    } else {
        for (Sint16 x = x1; x <= x2; ++x)
            pixelColorNolock(dst, x, y, color);
    }

    if (SDL_MUSTLOCK(dst))
        SDL_UnlockSurface(dst);
    return 0;
}

int vlineColor(SDL_Surface *dst, Sint16 x, Sint16 y1, Sint16 y2, Uint32 color) {
    SDL_Rect clip = getSurfaceClip(dst);
    Sint16 left = clip.x;
    Sint16 right = clip.x + clip.w - 1;
    Sint16 top = clip.y;
    Sint16 bottom = clip.y + clip.h - 1;

    if (y1 > y2)
        std::swap(y1, y2);
    if (y2 < top || y1 > bottom || x < left || x > right)
        return 0;
    if (y1 < top) y1 = top;
    if (y2 > bottom) y2 = bottom;
    Sint16 h = y2 - y1;
    if (h < 0)
        return 0;

    if (SDL_MUSTLOCK(dst) && !SDL_LockSurface(dst))
        return -1;

    if ((color & 255) == 255) {
        const SDL_PixelFormatDetails *fmt = SDL_GetPixelFormatDetails(dst->format);
        Uint32 mapped = SDL_MapRGBA(fmt, nullptr, (color >> 24) & 0xff, (color >> 16) & 0xff,
                                    (color >> 8) & 0xff, 255);
        int bpp = fmt->bytes_per_pixel;
        Uint8 *pixel = static_cast<Uint8 *>(dst->pixels) + bpp * x + dst->pitch * y1;
        for (int i = 0; i <= h; ++i, pixel += dst->pitch) {
            switch (bpp) {
            case 1: *pixel = static_cast<Uint8>(mapped); break;
            case 2: *reinterpret_cast<Uint16 *>(pixel) = static_cast<Uint16>(mapped); break;
            case 3:
                if (SDL_BYTEORDER == SDL_BIG_ENDIAN) {
                    pixel[0] = (mapped >> 16) & 0xff;
                    pixel[1] = (mapped >> 8) & 0xff;
                    pixel[2] = mapped & 0xff;
                } else {
                    pixel[0] = mapped & 0xff;
                    pixel[1] = (mapped >> 8) & 0xff;
                    pixel[2] = (mapped >> 16) & 0xff;
                }
                break;
            default: *reinterpret_cast<Uint32 *>(pixel) = mapped; break;
            }
        }
    } else {
        for (Sint16 y = y1; y <= y2; ++y)
            pixelColorNolock(dst, x, y, color);
    }

    if (SDL_MUSTLOCK(dst))
        SDL_UnlockSurface(dst);
    return 0;
}

int clipEncode(Sint16 x, Sint16 y, Sint16 left, Sint16 top, Sint16 right, Sint16 bottom) {
    int code = 0;
    if (x < left) code |= CLIP_LEFT_EDGE;
    else if (x > right) code |= CLIP_RIGHT_EDGE;
    if (y < top) code |= CLIP_TOP_EDGE;
    else if (y > bottom) code |= CLIP_BOTTOM_EDGE;
    return code;
}

int clipLine(SDL_Surface *dst, Sint16 *x1, Sint16 *y1, Sint16 *x2, Sint16 *y2) {
    SDL_Rect clip = getSurfaceClip(dst);
    Sint16 left = clip.x;
    Sint16 right = clip.x + clip.w - 1;
    Sint16 top = clip.y;
    Sint16 bottom = clip.y + clip.h - 1;

    while (true) {
        int code1 = clipEncode(*x1, *y1, left, top, right, bottom);
        int code2 = clipEncode(*x2, *y2, left, top, right, bottom);
        if (!(code1 | code2))
            return 1;
        if (code1 & code2)
            return 0;
        if (!code1) {
            std::swap(*x1, *x2);
            std::swap(*y1, *y2);
            code1 = code2;
        }
        float m = (*x2 != *x1) ? ((*y2 - *y1) / static_cast<float>(*x2 - *x1)) : 1.0f;
        if (code1 & CLIP_LEFT_EDGE) {
            *y1 += static_cast<Sint16>((left - *x1) * m);
            *x1 = left;
        } else if (code1 & CLIP_RIGHT_EDGE) {
            *y1 += static_cast<Sint16>((right - *x1) * m);
            *x1 = right;
        } else if (code1 & CLIP_BOTTOM_EDGE) {
            if (*x2 != *x1)
                *x1 += static_cast<Sint16>((bottom - *y1) / m);
            *y1 = bottom;
        } else if (code1 & CLIP_TOP_EDGE) {
            if (*x2 != *x1)
                *x1 += static_cast<Sint16>((top - *y1) / m);
            *y1 = top;
        }
    }
}

int lineColor(SDL_Surface *dst, Sint16 x1, Sint16 y1, Sint16 x2, Sint16 y2, Uint32 color) {
    if (!clipLine(dst, &x1, &y1, &x2, &y2))
        return 0;

    if (x1 == x2) {
        if (y1 < y2) return vlineColor(dst, x1, y1, y2, color);
        if (y1 > y2) return vlineColor(dst, x1, y2, y1, color);
        return pixelColor(dst, x1, y1, color);
    }
    if (y1 == y2) {
        return hlineColor(dst, x1, x2, y1, color);
    }

    int dx = x2 - x1;
    int dy = y2 - y1;
    int sx = (dx >= 0) ? 1 : -1;
    int sy = (dy >= 0) ? 1 : -1;

    if (SDL_MUSTLOCK(dst) && !SDL_LockSurface(dst))
        return -1;

    if ((color & 255) == 255) {
        const SDL_PixelFormatDetails *fmt = SDL_GetPixelFormatDetails(dst->format);
        Uint32 mapped = SDL_MapRGBA(fmt, nullptr, (color >> 24) & 0xff, (color >> 16) & 0xff,
                                    (color >> 8) & 0xff, 255);
        int bpp = fmt->bytes_per_pixel;
        dx = sx * dx + 1;
        dy = sy * dy + 1;
        int pixx = bpp;
        int pixy = dst->pitch;
        Uint8 *pixel = static_cast<Uint8 *>(dst->pixels) + pixx * x1 + pixy * y1;
        pixx *= sx;
        pixy *= sy;
        if (dx < dy) {
            std::swap(dx, dy);
            std::swap(pixx, pixy);
        }
        int y = 0;
        for (int x = 0; x < dx; ++x, pixel += pixx) {
            switch (bpp) {
            case 1: *pixel = static_cast<Uint8>(mapped); break;
            case 2: *reinterpret_cast<Uint16 *>(pixel) = static_cast<Uint16>(mapped); break;
            case 3:
                if (SDL_BYTEORDER == SDL_BIG_ENDIAN) {
                    pixel[0] = (mapped >> 16) & 0xff;
                    pixel[1] = (mapped >> 8) & 0xff;
                    pixel[2] = mapped & 0xff;
                } else {
                    pixel[0] = mapped & 0xff;
                    pixel[1] = (mapped >> 8) & 0xff;
                    pixel[2] = (mapped >> 16) & 0xff;
                }
                break;
            default: *reinterpret_cast<Uint32 *>(pixel) = mapped; break;
            }
            y += dy;
            if (y >= dx) {
                y -= dx;
                pixel += pixy;
            }
        }
    } else {
        int ax = std::abs(dx) << 1;
        int ay = std::abs(dy) << 1;
        int x = x1, y = y1;
        if (ax > ay) {
            int d = ay - (ax >> 1);
            while (x != x2) {
                pixelColorNolock(dst, static_cast<Sint16>(x), static_cast<Sint16>(y), color);
                if (d > 0 || (d == 0 && sx == 1)) {
                    y += sy;
                    d -= ax;
                }
                x += sx;
                d += ay;
            }
        } else {
            int d = ax - (ay >> 1);
            while (y != y2) {
                pixelColorNolock(dst, static_cast<Sint16>(x), static_cast<Sint16>(y), color);
                if (d > 0 || (d == 0 && sy == 1)) {
                    x += sx;
                    d -= ay;
                }
                y += sy;
                d += ax;
            }
        }
        pixelColorNolock(dst, static_cast<Sint16>(x), static_cast<Sint16>(y), color);
    }

    if (SDL_MUSTLOCK(dst))
        SDL_UnlockSurface(dst);
    return 0;
}

int lineRGBA(SDL_Surface *dst, Sint16 x1, Sint16 y1, Sint16 x2, Sint16 y2,
             Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    return lineColor(dst, x1, y1, x2, y2,
                     (static_cast<Uint32>(r) << 24) | (static_cast<Uint32>(g) << 16) |
                     (static_cast<Uint32>(b) << 8) | static_cast<Uint32>(a));
}

int aalineColorInt(SDL_Surface *dst, Sint16 x1, Sint16 y1, Sint16 x2, Sint16 y2,
                   Uint32 color, int draw_endpoint) {
    if (!clipLine(dst, &x1, &y1, &x2, &y2))
        return 0;

    Sint32 xx0 = x1, yy0 = y1, xx1 = x2, yy1 = y2;
    if (yy0 > yy1) {
        std::swap(yy0, yy1);
        std::swap(xx0, xx1);
    }

    int dx = xx1 - xx0;
    int dy = yy1 - yy0;
    int xdir = 1;
    if (dx < 0) {
        xdir = -1;
        dx = -dx;
    }

    if (dx == 0) return vlineColor(dst, x1, y1, y2, color);
    if (dy == 0) return hlineColor(dst, x1, x2, y1, color);
    if (dx == dy) return lineColor(dst, x1, y1, x2, y2, color);

    int result = 0;
    Uint32 erracc = 0;
    constexpr Uint32 intshift = 32 - 8;

    if (SDL_MUSTLOCK(dst) && !SDL_LockSurface(dst))
        return -1;

    result |= pixelColorNolock(dst, x1, y1, color);

    if (dy > dx) {
        Uint32 erradj = (static_cast<Uint32>(dx << 16) / static_cast<Uint32>(dy)) << 16;
        int x0pxdir = xx0 + xdir;
        while (--dy) {
            Uint32 erracctmp = erracc;
            erracc += erradj;
            if (erracc <= erracctmp) {
                xx0 = x0pxdir;
                x0pxdir += xdir;
            }
            yy0++;
            Uint32 wgt = (erracc >> intshift) & 255;
            result |= pixelColorWeightNolock(dst, static_cast<Sint16>(xx0), static_cast<Sint16>(yy0), color, 255 - wgt);
            result |= pixelColorWeightNolock(dst, static_cast<Sint16>(x0pxdir), static_cast<Sint16>(yy0), color, wgt);
        }
    } else {
        Uint32 erradj = (static_cast<Uint32>(dy << 16) / static_cast<Uint32>(dx)) << 16;
        int y0p1 = yy0 + 1;
        while (--dx) {
            Uint32 erracctmp = erracc;
            erracc += erradj;
            if (erracc <= erracctmp) {
                yy0 = y0p1;
                y0p1++;
            }
            xx0 += xdir;
            Uint32 wgt = (erracc >> intshift) & 255;
            result |= pixelColorWeightNolock(dst, static_cast<Sint16>(xx0), static_cast<Sint16>(yy0), color, 255 - wgt);
            result |= pixelColorWeightNolock(dst, static_cast<Sint16>(xx0), static_cast<Sint16>(y0p1), color, wgt);
        }
    }

    if (draw_endpoint)
        result |= pixelColorNolock(dst, x2, y2, color);

    if (SDL_MUSTLOCK(dst))
        SDL_UnlockSurface(dst);
    return result;
}

int aalineRGBA(SDL_Surface *dst, Sint16 x1, Sint16 y1, Sint16 x2, Sint16 y2,
               Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    return aalineColorInt(dst, x1, y1, x2, y2,
                          (static_cast<Uint32>(r) << 24) | (static_cast<Uint32>(g) << 16) |
                          (static_cast<Uint32>(b) << 8) | static_cast<Uint32>(a), 1);
}

}  // namespace

namespace ecl {
/* -------------------- Graphics primitives -------------------- */

void frame(const GC &gc, int x, int y, int w, int h) {
    hline(gc, x, y, w);
    hline(gc, x, y + h - 1, w);
    vline(gc, x, y, h);
    vline(gc, x + w - 1, y, h);
}

void line(const GC &gc, int x1, int y1, int x2, int y2) {
    gc.drawable->line(gc, x1, y1, x2, y2);
}

/* -------------------- Clipping helper routines -------------------- */
namespace {

    inline bool NOCLIP(const GS &gs) {
        return gs.flags & GS_NOCLIP;
    }

    bool clip_hline(const GS &gs, int &x, int y, int &w) {
        const Rect &cliprect = gs.clipRect;

        if (y < cliprect.y || y >= cliprect.y + cliprect.h)
            return false;

        int d = x - cliprect.x;
        if (d < 0) {
            w += d;
            x = cliprect.x;
        }
        d = (cliprect.x + cliprect.w) - (x + w);
        if (d < 0)
            w += d;
        return w > 0;
    }

    bool clip_vline(const GS &gs, int x, int &y, int &h) {
        const Rect &cliprect = gs.clipRect;

        if (x < cliprect.x || x >= cliprect.x + cliprect.w)
            return false;

        int d = y - cliprect.y;
        if (d < 0) {
            h += d;
            y = cliprect.y;
        }
        d = cliprect.y + cliprect.h - (y + h);
        if (d < 0)
            h += d;
        return h > 0;
    }

    bool clip_blit(Rect cliprect, int &x, int &y, Rect &r) {
        cliprect.x += r.x - x;
        cliprect.y += r.y - y;
        cliprect.intersect(r);

        if (cliprect.w > 0 && cliprect.h > 0) {
            x += cliprect.x - r.x;
            y += cliprect.y - r.y;
            r = cliprect;
            return true;
        }
        return false;
    }

    bool clip_rect(const GS &gs, Rect &r) {
        r.intersect(gs.clipRect);
        return r.w > 0 && r.h > 0;
    }

    inline bool clip_pixel(const GS &gs, int x, int y) {
        return gs.clipRect.contains(x, y);
    }

}  // namespace

/* -------------------- Drawable implementation -------------------- */

/* `Xlib.h' also defines a type named `Drawable' so we have to specify
   the namespace explicitly and cannot simply use a using-declaration. */

void Drawable::set_pixels(const GS &gs, int n, const int *x, const int *y) {
    const int *xp = x, *yp = y;
    for (int i = n; i; --i)
        set_pixel(gs, *xp++, *yp++);
}

void Drawable::hline(const GS &gs, int x, int y, int w) {
    for (int i = w; i; --i)
        set_pixel(gs, x++, y);
}

void Drawable::vline(const GS &gs, int x, int y, int h) {
    for (int i = h; i; --i)
        set_pixel(gs, x, y++);
}

void Drawable::box(const GS &gs, int x, int y, int w, int h) {
    for (int i = h; i; --i)
        hline(gs, x, y--, w);
}

void Drawable::line(const GS &, int /*x1*/, int /*y1*/, int /*x2*/, int /*y2*/) {
}

namespace {

    /* ---------- Generic Surface implementation ---------- */
    template <class PIXELT>
    class TSurface : virtual public Surface {
    public:
        explicit TSurface(SDL_Surface* s = nullptr, bool _has_alpha = true)
            : Surface(s, _has_alpha) {}

        PIXELT *pixel_pointer(int x, int y) {
            return static_cast<PIXELT *>(Surface::pixel_pointer(x, y));
        }

        /* ---------- Drawable interface ---------- */

        PackedColor get_pixel(int x, int y) override { return *pixel_pointer(x, y); }

        void set_pixel(const GS &gs, int x, int y) override {
            if (NOCLIP(gs) || clip_pixel(gs, x, y)) {
                *pixel_pointer(x, y) = gs.pcolor;
            }
        }

        void set_pixels(const GS &gs, int n, const int *xlist, const int *ylist, Uint32 color) {
            const int *xp = xlist, *yp = ylist;
            if (NOCLIP(gs)) {
                for (int i = n; i > 0; --i) {
                    int x = *xp++, y = *yp++;
                    *pixel_pointer(x, y) = gs.pcolor;
                }
            } else {
                for (int i = n; i > 0; --i) {
                    int x = *xp++, y = *yp++;
                    if (clip_pixel(gs, x, y))
                        *pixel_pointer(x, y) = gs.pcolor;
                }
            }
        }

        void hline(const GS &gs, int x, int y, int w) override {
            if (NOCLIP(gs) || clip_hline(gs, x, y, w)) {
                PIXELT *dst = pixel_pointer(x, y);
                for (; w > 0; --w)
                    *dst++ = gs.pcolor;
            }
        }

        void vline(const GS &gs, int x, int y, int h) override {
            if (NOCLIP(gs) || clip_vline(gs, x, y, h)) {
                PIXELT *dst = pixel_pointer(x, y);
                int offset = pitch() / bypp();
                for (; h > 0; --h) {
                    *dst = gs.pcolor;
                    dst += offset;
                }
            }
        }
    };

    typedef TSurface<Uint8> Surface8;
    typedef TSurface<Uint16> Surface16;
    typedef TSurface<Uint32> Surface32;

    /* ---------- Surface24 ---------- */

    class Surface24 : virtual public Surface {
    public:
        explicit Surface24(SDL_Surface* s = nullptr, bool _has_alpha = true)
            : Surface(s, _has_alpha) {}

        void set_pixel(const GS &gs, int x, int y) override {
            if (NOCLIP(gs) || clip_pixel(gs, x, y)) {
                Uint8 *p = static_cast<Uint8 *>(pixel_pointer(x, y));
                SDL_GetRGB(gs.pcolor, SDL_GetPixelFormatDetails(m_surface->format), nullptr, p, p + 1, p + 2);
            }
        }

        Uint32 get_pixel(int x, int y) override {
            Uint8 *p = static_cast<Uint8 *>(pixel_pointer(x, y));
            return SDL_MapRGB(SDL_GetPixelFormatDetails(m_surface->format), nullptr, p[0], p[1], p[2]);
        }
    };

}  // namespace

/* -------------------- Surface -------------------- */

Surface::Surface(SDL_Surface *surface, bool _has_alpha) {
    static std::string lastErrorMessage;
    hasAlpha = _has_alpha;
    pixel_format = hasAlpha ? SDL_PIXELFORMAT_ARGB8888 : SDL_PIXELFORMAT_XRGB8888;
    if (!surface)
        throw XGeneric("Error: Tried to convert null surface.");
    m_surface = SDL_ConvertSurface(surface, pixel_format);
    SDL_DestroySurface(surface);
    if (!m_surface) {
        if (lastErrorMessage.empty()) {
            lastErrorMessage = std::string("SDL_ConvertSurface failed: ") + SDL_GetError();
            throw XSDLError(lastErrorMessage);
        } else {
            throw XGeneric(lastErrorMessage);
        }
    }
}


Surface::~Surface() {
    SDL_DestroySurface(m_surface);
}

void Surface::lock() {
    if (SDL_MUSTLOCK(m_surface))
        SDL_LockSurface(m_surface);
}

void Surface::unlock() {
    if (SDL_MUSTLOCK(m_surface))
        SDL_UnlockSurface(m_surface);
}

PackedColor Surface::map_color(int r, int g, int b) {
    return SDL_MapRGB(SDL_GetPixelFormatDetails(m_surface->format), nullptr, r, g, b);
}

PackedColor Surface::map_color(int r, int g, int b, int a) {
    return SDL_MapRGBA(SDL_GetPixelFormatDetails(m_surface->format), nullptr, r, g, b, a);
}

void Surface::box(const GS &gs, int x, int y, int w, int h) {
    Rect r(x, y, w, h);
    if (NOCLIP(gs) || clip_rect(gs, r)) {
        SDL_Rect dr;
        sdl::copy_rect(dr, r);
        SDL_FillSurfaceRect(m_surface, &dr, gs.pcolor);
    }
}

void Surface::line(const GS &gs, int x1, int y1, int x2, int y2) {
    SDL_Rect s;
    sdl::copy_rect(s, gs.clipRect);
    SDL_SetSurfaceClipRect(m_surface, &s);

    Uint8 r, g, b, a;
    SDL_GetRGBA(gs.pcolor, SDL_GetPixelFormatDetails(m_surface->format), nullptr, &r, &g, &b, &a);

    if (has_flags(gs.flags, GS_ANTIALIAS))
        aalineRGBA(m_surface, x1, y1, x2, y2, r, g, b, a);
    else
        lineRGBA(m_surface, x1, y1, x2, y2, r, g, b, a);

    SDL_SetSurfaceClipRect(m_surface, nullptr);
}

void Surface::blit(const GS &gs, int x, int y, const Surface *s, const Rect &r_) {
    Rect r(r_);
    if (NOCLIP(gs) || clip_blit(gs.clipRect, x, y, r)) {
        SDL_Rect r1;
        SDL_Rect r2;
        sdl::copy_rect(r1, r);
        r2.x = x;
        r2.y = y;
        SDL_BlitSurface(s->m_surface, &r1, m_surface, &r2);
    }
}

void Surface::blit(const GS &gs, int x, int y, const Surface *surface) {
    if (surface != nullptr) {
        blit(gs, x, y, surface, surface->size());
    }
}

void Surface::set_color_key(int r, int g, int b) {
    Uint32 color = map_color(r, g, b);
    SDL_SetSurfaceColorKey(get_surface(), true, color);
    SDL_SetSurfaceRLE(get_surface(), true);
}

void Surface::set_alpha(int a) {
    if (hasAlpha)
        SDL_SetSurfaceAlphaMod(get_surface(), a);
    else
        fprintf(stderr, "Trying to set alpha channel on a surface without alpha channel.\n");
}

void Surface::set_brightness(int a) {
    SDL_SetSurfaceColorMod(get_surface(), a, a, a);
}

std::unique_ptr<Surface> Surface::zoom(int w, int h) {
    std::unique_ptr<Surface> s_new = MakeSurface(w, h);
    BlitScaled(get_surface(), nullptr, s_new->get_surface(), nullptr);
    return s_new;
}

std::unique_ptr<Surface> Surface::make_surface(SDL_Surface *sdlSurface, bool _has_alpha) {
    if (!sdlSurface) {
        fprintf(stderr, "Could not create SDL surface, error message: %s\n", SDL_GetError());
        assert(false);
    }
    // The constructor will change the surface's pixel format to a 32-bit one.
    // Note: We may use _has_alpha to choose a different bit depth. I tested
    // Surface32 vs. Surface24 and found that Surface32 is about 0.3% faster
    // on my system. -- AL
    return std::make_unique<Surface32>(sdlSurface, _has_alpha);
}


/* -------------------- Screen -------------------- */

/* `Xlib.h' also defines a type named `Screen' so we have to specify
   the namespace explicitly and cannot simply use a using-declaration. */

Screen *Screen::m_instance = nullptr;

Screen *Screen::get_instance() {
    return m_instance;
}

Screen::Screen(SDL_Window *window, int surface_w, int surface_h)
    : m_window(window),
      m_renderer(nullptr),
      m_texture(nullptr),
      updateAll(true),
      needsPresent(true),
      last_window_w(0),
      last_window_h(0),
      m_brightness(1.0f) {
    m_surface = Surface::make_surface(
            SDL_CreateSurface(surface_w, surface_h, SDL_PIXELFORMAT_ARGB8888),
            NO_ALPHA);
    m_sdlsurface = m_surface->get_surface();
    assert(m_window);
    assert(m_surface);
    assert(m_instance == nullptr);
    m_instance = this;

    m_renderer = SDL_CreateRenderer(m_window, nullptr);
    if (m_renderer) {
        SDL_SetRenderVSync(m_renderer, 0);
        SDL_SetRenderLogicalPresentation(m_renderer, surface_w, surface_h,
                                         SDL_LOGICAL_PRESENTATION_LETTERBOX);
        m_texture = SDL_CreateTexture(m_renderer, m_sdlsurface->format,
                                      SDL_TEXTUREACCESS_STREAMING, surface_w, surface_h);
        if (m_texture) {
            SDL_SetTextureScaleMode(m_texture, SDL_SCALEMODE_LINEAR);
        } else {
            fprintf(stderr, "ecl::Screen: SDL_CreateTexture failed: %s\n", SDL_GetError());
        }
    } else {
        fprintf(stderr, "ecl::Screen: SDL_CreateRenderer failed: %s\n", SDL_GetError());
    }

    int ww = 0, wh = 0;
    SDL_GetWindowSizeInPixels(m_window, &ww, &wh);
    last_window_w = ww;
    last_window_h = wh;
}

Screen::~Screen() {
    if (m_texture) {
        SDL_DestroyTexture(m_texture);
        m_texture = nullptr;
    }
    if (m_renderer) {
        SDL_DestroyRenderer(m_renderer);
        m_renderer = nullptr;
    }
    m_instance = nullptr;
}

void Screen::update_all() {
    updateAll = true;
}

void Screen::update_rect(const Rect &r) {
    if (dirtyRects.size() < 200)
        dirtyRects.push_back(r);
    else
        update_all();
}

void Screen::flush_updates() {
    if (!m_renderer || !m_texture || !m_sdlsurface)
        return;

    int sw = width();
    int sh = height();
    if (sw <= 0 || sh <= 0)
        return;

    int ww = 0, wh = 0;
    SDL_GetWindowSizeInPixels(m_window, &ww, &wh);
    if (ww <= 0 || wh <= 0)
        return;

    if (ww != last_window_w || wh != last_window_h) {
        last_window_w = ww;
        last_window_h = wh;
        needsPresent = true;
    }

    bool has_new_content = updateAll || !dirtyRects.empty();
    if (!has_new_content && !needsPresent)
        return;

    if (has_new_content) {
        const int bpp = SDL_GetPixelFormatDetails(m_sdlsurface->format)->bytes_per_pixel;
        SDL_Rect uploadRect = {0, 0, sw, sh};
        bool partial = false;

        if (!updateAll) {
            dirtyRects.intersect(size());
            if (!dirtyRects.empty()) {
                int minx = sw, miny = sh, maxx = 0, maxy = 0;
                for (const auto &r : dirtyRects) {
                    if (r.w <= 0 || r.h <= 0)
                        continue;
                    minx = std::min(minx, r.x);
                    miny = std::min(miny, r.y);
                    maxx = std::max(maxx, r.x + r.w);
                    maxy = std::max(maxy, r.y + r.h);
                }
                if (maxx > minx && maxy > miny) {
                    uploadRect = {minx, miny, maxx - minx, maxy - miny};
                    partial = (minx > 0 || miny > 0 || maxx < sw || maxy < sh);
                } else {
                    has_new_content = false;
                }
            } else {
                has_new_content = false;
            }
        }

        if (has_new_content) {
            void *pixels = nullptr;
            int pitch = 0;
            if (SDL_LockTexture(m_texture, partial ? &uploadRect : nullptr, &pixels, &pitch)) {
                const int copyBytes = uploadRect.w * bpp;
                if (!partial && pitch == m_sdlsurface->pitch) {
                    memcpy(pixels, m_sdlsurface->pixels, (size_t)sh * m_sdlsurface->pitch);
                } else {
                    const Uint8 *src = static_cast<const Uint8 *>(m_sdlsurface->pixels)
                                     + (size_t)uploadRect.y * m_sdlsurface->pitch
                                     + (size_t)uploadRect.x * bpp;
                    Uint8 *dst = static_cast<Uint8 *>(pixels);
                    for (int y = 0; y < uploadRect.h; ++y) {
                        memcpy(dst, src, copyBytes);
                        src += m_sdlsurface->pitch;
                        dst += pitch;
                    }
                }
                SDL_UnlockTexture(m_texture);
            }
            needsPresent = true;
        }
        dirtyRects.clear();
        updateAll = false;
    }

    if (!needsPresent)
        return;

    SDL_SetRenderColorScale(m_renderer, 1.0f);
    SDL_SetRenderDrawColor(m_renderer, 0, 0, 0, 255);
    SDL_RenderClear(m_renderer);
    bool scaled = SDL_SetRenderColorScale(m_renderer, m_brightness);
    if (!scaled) {
        float clamped = std::min(m_brightness, 1.0f);
        Uint8 c = (Uint8)(clamped * 255.0f + 0.5f);
        SDL_SetTextureColorMod(m_texture, c, c, c);
    } else {
        SDL_SetTextureColorMod(m_texture, 255, 255, 255);
    }
    SDL_RenderTexture(m_renderer, m_texture, nullptr, nullptr);
    if (scaled) {
        SDL_SetRenderColorScale(m_renderer, 1.0f);
    }
    SDL_RenderPresent(m_renderer);
    needsPresent = false;
}

void Screen::set_brightness_scale(float b) {
    if (b < 0.0f) b = 0.0f;
    if (m_brightness == b)
        return;
    m_brightness = b;
    needsPresent = true;
    flush_updates();
}

void Screen::reinitScaler() {
    needsPresent = true;
}

SDL_Rect Screen::get_viewport() const {
    SDL_FRect frect = {0.0f, 0.0f, 0.0f, 0.0f};
    if (m_renderer && SDL_GetRenderLogicalPresentationRect(m_renderer, &frect)) {
        return SDL_Rect{
            (int)(frect.x + 0.5f),
            (int)(frect.y + 0.5f),
            (int)(frect.w + 0.5f),
            (int)(frect.h + 0.5f)
        };
    }
    int ww = 0, wh = 0;
    SDL_GetWindowSizeInPixels(m_window, &ww, &wh);
    return SDL_Rect{0, 0, ww, wh};
}

void Screen::window_to_screen(float wx, float wy, int &sx, int &sy) const {
    int sw = width();
    int sh = height();
    if (sw <= 0 || sh <= 0) {
        sx = 0;
        sy = 0;
        return;
    }
    float lx = 0.0f, ly = 0.0f;
    if (m_renderer && SDL_RenderCoordinatesFromWindow(m_renderer, wx, wy, &lx, &ly)) {
        sx = Clamp((int)(lx + 0.5f), 0, sw - 1);
        sy = Clamp((int)(ly + 0.5f), 0, sh - 1);
        return;
    }
    int ww = window_width();
    int wh = window_height();
    if (ww <= 0 || wh <= 0) {
        sx = 0;
        sy = 0;
        return;
    }
    sx = Clamp((int)((double)(wx * sw) / (double)ww + 0.5), 0, sw - 1);
    sy = Clamp((int)((double)(wy * sh) / (double)wh + 0.5), 0, sh - 1);
}

void Screen::window_to_screen(int wx, int wy, int &sx, int &sy) const {
    window_to_screen((float)wx, (float)wy, sx, sy);
}

Rect Screen::size() const {
    return Rect(0, 0, width(), height());
}

int Screen::width() const {
    return m_sdlsurface ? m_sdlsurface->w : 0;
}

int Screen::height() const {
    return m_sdlsurface ? m_sdlsurface->h : 0;
}

Rect Screen::window_size() const {
    return Rect(0, 0, window_width(), window_height());
}

int Screen::window_width() const {
    int w = 0, h = 0;
    SDL_GetWindowSize(m_window, &w, &h);
    return w;
}

int Screen::window_height() const {
    int w = 0, h = 0;
    SDL_GetWindowSize(m_window, &w, &h);
    return h;
}

/* -------------------- Functions -------------------- */

std::unique_ptr<Surface> Duplicate(const Surface *s) {
    assert(s);
    SDL_Surface *sdls = s->get_surface();
    SDL_Surface *copy = SDL_DuplicateSurface(sdls);
    return std::unique_ptr<Surface>(Surface::make_surface(copy));
}

void SavePNG(const Surface *s, const std::string &filename) {
    IMG_SavePNG(s->get_surface(), filename.c_str());
}

void TintRect(Surface *s, Rect rect, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    std::unique_ptr<Surface> copy(Grab(s, rect));
    if (copy.get()) {
        copy->set_alpha(a);

        GC gc(s);
        set_color(gc, r, g, b);
        box(gc, rect);
        blit(gc, rect.x, rect.y, copy.get());
    }
}

static SDL_Surface* CropSurface(SDL_Surface* surface, SDL_Rect rect) {
    SDL_Surface *cropped = SDL_CreateSurface(rect.w, rect.h, surface->format);
    if (cropped == nullptr)
        return nullptr;

    SDL_Rect bounds;
    bounds.x = 0;
    bounds.y = 0;
    bounds.w = rect.w;
    bounds.h = rect.h;
    SDL_BlitSurface(surface, &rect, cropped, &bounds);

    return cropped;
}

std::unique_ptr<Surface> Grab(const Surface *s, Rect &r) {
    if (s == nullptr)
        return nullptr;

    int x = 0;
    int y = 0;
    clip_blit(s->size(), x, y, r);

    SDL_Rect rect;
    sdl::copy_rect(rect, r);
    SDL_Surface *sdls = s->get_surface();
    SDL_Surface *copy = CropSurface(sdls, rect);
    return Surface::make_surface(copy);
}

// LoadImage is already defined as a macro in some Windows header file
#undef LoadImage

std::unique_ptr<Surface> LoadImage(const char *filename) {
    return Surface::make_surface(IMG_Load(filename));
}

std::unique_ptr<Surface> LoadImage(SDL_IOStream *src, bool freesrc) {
    return Surface::make_surface(IMG_Load_IO(src, freesrc));
}

std::unique_ptr<Surface> MakeSurface(int w, int h) {
    SDL_Surface *surface =
        SDL_CreateSurface(w, h, SDL_PIXELFORMAT_ARGB8888);
    if (surface == nullptr)
        return nullptr;
    return Surface::make_surface(surface);
}

std::unique_ptr<Surface> MakeSurface(void *data, int w, int h, int bipp, int pitch,
                                          const RGBA_Mask &mask) {
    SDL_PixelFormat format = SDL_GetPixelFormatForMasks(bipp, mask.r, mask.g, mask.b, mask.a);
    SDL_Surface *surface =
        SDL_CreateSurfaceFrom(w, h, format, data, pitch);
    if (surface == nullptr)
        return nullptr;
    return Surface::make_surface(surface);
}

void BlitScaled(SDL_Surface* src, SDL_Rect* srcrect, SDL_Surface* dst, SDL_Rect* dstrect, ScalerMode mode) {
    SDL_BlitSurfaceScaled(src, srcrect, dst, dstrect, (mode == SC_SDL) ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
}

} // namespace ecl
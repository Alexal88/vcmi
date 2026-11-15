/*
 * ScreenDamage.h, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>

/// Physical-pixel upload bounds. One union keeps bookkeeping bounded; unknown
/// writes and buffer replacement explicitly invalidate the whole texture.
class ScreenDamage
{
public:
	struct Region { int x, y, w, h; };
	void resize(int width, int height)
	{
		if(width != w || height != h) { w = width; h = height; invalidate(); }
	}
	void invalidate() { dirty = Region{0, 0, w, h}; }
	void add(int x, int y, int width, int height)
	{
		if(width <= 0 || height <= 0 || w <= 0 || h <= 0) return;
		int64_t left = std::max<int64_t>(0, x), top = std::max<int64_t>(0, y);
		int64_t right = std::min<int64_t>(w, int64_t(x) + width);
		int64_t bottom = std::min<int64_t>(h, int64_t(y) + height);
		if(left >= right || top >= bottom) return;
		if(dirty)
		{
			left = std::min<int64_t>(left, dirty->x);
			top = std::min<int64_t>(top, dirty->y);
			right = std::max<int64_t>(right, int64_t(dirty->x) + dirty->w);
			bottom = std::max<int64_t>(bottom, int64_t(dirty->y) + dirty->h);
		}
		dirty = Region{int(left), int(top), int(right - left), int(bottom - top)};
		if((right - left) * (bottom - top) >= int64_t(w) * h - int64_t(w) * h / 4) invalidate();
	}
	std::optional<Region> consume() { return std::exchange(dirty, std::nullopt); }
private:
	int w = 0, h = 0;
	std::optional<Region> dirty;
};

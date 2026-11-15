/*
 * MapRasterQuality.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../render/RenderingQuality.h"
#include <limits>

/// Quality repair applies only to unchanged cached tiles; changed/scrolled tiles repaint immediately.
class MapRasterQuality
{
	bool reducedRaster = false;
	int remainingRestorations = 0;
public:
	void begin(const RenderingQuality & quality, int scaling)
	{
		reducedRaster = quality.constrained() && scaling > 1;
		remainingRestorations = quality.mode() == RenderingQuality::Mode::Full
			? std::numeric_limits<int>::max() : 64;
	}
	bool reduced() const { return reducedRaster; }
	bool repaintCachedTile(bool cachedReduced)
	{
		if(!cachedReduced || reducedRaster || remainingRestorations == 0)
			return false;
		--remainingRestorations;
		return true;
	}
};

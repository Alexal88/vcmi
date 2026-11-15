/*
 * SceneQualityRaster.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "render/Canvas.h"
#include "render/Colors.h"

/// Native-scale scratch for map tiles/battle scenes; full-resolution UI stays on the destination.
class SceneQualityRaster
{
	std::unique_ptr<Canvas> reduced;
	Point dimensions;
	bool dirty = false;

	void clear()
	{
		reduced->drawColor(Rect(Point(0, 0), dimensions), Colors::TRANSPARENCY);
	}

public:
	Canvas & begin(Canvas & target, const Point & size, bool constrained)
	{
		if(!constrained || target.getScalingFactor() <= 1)
		{
			reduced.reset();
			dirty = false;
			return target;
		}
		if(!reduced || dimensions != size)
		{
			dimensions = size;
			reduced = std::make_unique<Canvas>(size, CanvasScalingPolicy::IGNORE);
			reduced->applyTransparency(true);
		}
		clear();
		dirty = true;
		return *reduced;
	}

	bool active() const { return reduced != nullptr; }
	Canvas & scene(Canvas & target)
	{
		dirty = reduced != nullptr;
		return reduced ? *reduced : target;
	}

	void flush(Canvas & target, const Point & targetSize)
	{
		if(!reduced || !dirty)
			return;
		target.drawScaled(*reduced, Point(0, 0), targetSize);
		clear();
		dirty = false;
	}
};

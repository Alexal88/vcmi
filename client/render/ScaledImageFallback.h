/*
 * ScaledImageFallback.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>

namespace ScaledImageFallback
{

template<typename LoadImage>
auto find(int8_t requestedScale, bool optionalImage, LoadImage && loadImage)
{
	using Image = std::invoke_result_t<LoadImage &, int8_t>;
	using Result = std::pair<int8_t, Image>;

	for (int8_t scale = 4; scale > (optionalImage ? 0 : 1); --scale)
	{
		if (scale == requestedScale)
			continue;

		auto image = loadImage(scale);
		if (image)
			return std::optional<Result>{std::in_place, scale, std::move(image)};
	}

	return std::optional<Result>{};
}

}

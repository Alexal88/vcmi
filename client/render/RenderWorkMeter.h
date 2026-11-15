/*
 * RenderWorkMeter.h, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#pragma once

#include "RenderingQuality.h"
#include <cassert>
#include <functional>
#include <utility>

/// Rendering-thread CPU work only. Nested render preparation is included once.
class RenderWorkMeter
{
public:
	using Clock = std::function<std::optional<std::chrono::nanoseconds>()>;
	class Scope
	{
		RenderWorkMeter & owner;
	public:
		explicit Scope(RenderWorkMeter & owner) : owner(owner) { owner.enter(); }
		~Scope() { owner.leave(); }
		Scope(const Scope &) = delete;
		Scope & operator=(const Scope &) = delete;
	};

	explicit RenderWorkMeter(Clock clock = RenderingQuality::threadCpuTime)
		: clock(std::move(clock))
	{
		assert(this->clock);
	}
	RenderWorkMeter(const RenderWorkMeter &) = delete;
	RenderWorkMeter & operator=(const RenderWorkMeter &) = delete;
	void beginFrame()
	{
		assert(depth == 0);
		total = std::chrono::nanoseconds::zero();
		valid = true;
		observed = false;
		started.reset();
	}
	Scope measure() { return Scope(*this); }
	std::optional<std::chrono::nanoseconds> work() const
	{
		assert(depth == 0);
		return valid && observed ? std::optional<std::chrono::nanoseconds>(total) : std::nullopt;
	}

private:
	Clock clock;
	std::chrono::nanoseconds total{};
	std::optional<std::chrono::nanoseconds> started;
	unsigned depth = 0;
	bool valid = true;
	bool observed = false;
	void enter()
	{
		if(depth++ == 0)
		{
			observed = true;
			started = clock();
			valid = valid && started.has_value();
		}
	}
	void leave()
	{
		assert(depth != 0);
		if(--depth != 0)
			return;
		const auto finished = clock();
		if(valid && started && finished && *finished >= *started)
			total += *finished - *started;
		else
			valid = false;
		started.reset();
	}
};

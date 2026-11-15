/*
 * RenderingQuality.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "RenderingQuality.h"

#include <ctime>
#include <algorithm>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

RenderingQuality::RenderingQuality() = default;

RenderingQuality::RenderingQuality(Policy policy)
	: policy(policy)
{
}

RenderingQuality::Mode RenderingQuality::parseMode(std::string_view value)
{
	if(value == "full")
		return Mode::Full;
	if(value == "economy")
		return Mode::Economy;
	return Mode::Auto;
}

std::optional<std::chrono::nanoseconds> RenderingQuality::threadCpuTime()
{
#if defined(CLOCK_THREAD_CPUTIME_ID)
	timespec result{};
	if(clock_gettime(CLOCK_THREAD_CPUTIME_ID, &result) == 0)
		return std::chrono::seconds(result.tv_sec) + std::chrono::nanoseconds(result.tv_nsec);
#elif defined(_WIN32)
	FILETIME creation{}, exit{}, kernel{}, user{};
	if(GetThreadTimes(GetCurrentThread(), &creation, &exit, &kernel, &user))
	{
		const auto ticks = [](const FILETIME & value)
		{
			return (static_cast<uint64_t>(value.dwHighDateTime) << 32) | value.dwLowDateTime;
		};
		return std::chrono::nanoseconds((ticks(kernel) + ticks(user)) * 100);
	}
#endif
	return std::nullopt;
}

bool RenderingQuality::update(Mode mode, const MemoryInput & memory, const RenderWorkInput & render, Clock::time_point now)
{
	const State before = currentState;
	const auto fresh = [&](Clock::time_point sampledAt)
	{
		return sampledAt <= now && now - sampledAt <= policy.maximumSampleAge;
	};
	const bool memoryFresh = fresh(memory.sampledAt);
	if(memoryFresh && memory.condition != MemoryCondition::Unknown
		&& (!lastMemorySample || memory.sampledAt > *lastMemorySample))
	{
		lastMemorySample = memory.sampledAt;
		measuredMemoryPressure = memory.condition == MemoryCondition::Pressure;
	}
	if(memoryFresh && memory.warningEpoch > lastWarningEpoch)
	{
		lastWarningEpoch = memory.warningEpoch;
		lastWarning = now;
		warningActive = true;
	}

	const bool validWork = render.threadCpuWork && render.threadCpuWork->count() >= 0
		&& render.frameBudget.count() > 0 && fresh(render.sampledAt);
	const bool newWork = validWork && (!lastRenderSample || render.sampledAt > *lastRenderSample);
	bool renderPressure = false;
	if(newWork)
	{
		if(lastRenderSample && render.sampledAt - *lastRenderSample > policy.maximumSampleAge)
		{
			renderWindowStarted.reset();
			renderWindow.clear();
			healthySince.reset();
		}
		lastRenderSample = render.sampledAt;
		if(!renderWindowStarted)
			renderWindowStarted = render.sampledAt;
		const auto bucketWidth = std::max(std::chrono::nanoseconds(1),
			std::chrono::duration_cast<std::chrono::nanoseconds>(policy.overloadDuration) / 16);
		while(!renderWindow.empty() && renderWindow.front().last < render.sampledAt - policy.overloadDuration)
			renderWindow.pop_front();
		if(renderWindow.empty() || render.sampledAt - renderWindow.back().first >= bucketWidth)
			renderWindow.push_back({render.sampledAt, render.sampledAt});
		auto & bucket = renderWindow.back();
		bucket.last = render.sampledAt;
		++bucket.samples;
		bucket.overBudget += *render.threadCpuWork > render.frameBudget;
		bucket.work += render.threadCpuWork->count();
		bucket.budget += render.frameBudget.count();
		// Sixteen time buckets bound storage independently of the frame rate.
		while(renderWindow.size() > 18)
			renderWindow.pop_front();
		size_t samples = 0, overBudget = 0;
		long double work = 0, budget = 0;
		for(const auto & entry : renderWindow)
		{
			samples += entry.samples;
			overBudget += entry.overBudget;
			work += entry.work;
			budget += entry.budget;
		}
		renderPressure = render.sampledAt - *renderWindowStarted >= policy.overloadDuration
			&& overBudget >= policy.minimumOverloadSamples && overBudget * 4 >= samples * 3 && work > budget;
		if(render.threadCpuWork->count() <= render.frameBudget.count() * 0.8)
		{
			if(!healthySince)
				healthySince = render.sampledAt;
		}
		else
			healthySince.reset();
	}
	else if(!validWork)
	{
		renderWindowStarted.reset();
		renderWindow.clear();
		healthySince.reset();
	}

	if(measuredMemoryPressure)
		healthySince.reset();
	const bool warningQuiet = !lastWarning || now - *lastWarning >= policy.warningQuietDuration;
	const bool healthy = newWork && healthySince && render.sampledAt - *healthySince >= policy.healthyDuration;
	const bool memoryPressure = measuredMemoryPressure || (warningActive && !warningQuiet);

	if(mode == Mode::Full)
	{
		currentState = State::Normal;
		currentReason = Reason::None;
		recoveringSince.reset();
	}
	else if(mode == Mode::Economy)
	{
		currentState = State::Constrained;
		currentReason = Reason::Manual;
		recoveringSince.reset();
	}
	else if(memoryPressure || renderPressure)
	{
		currentState = State::Constrained;
		currentReason = memoryPressure ? (renderPressure ? Reason::Both : Reason::Memory) : Reason::Render;
		recoveringSince.reset();
	}
	else if(previousMode != Mode::Auto)
	{
		currentState = State::Normal;
		currentReason = Reason::None;
		recoveringSince.reset();
	}
	else if(currentState == State::Constrained && healthy && !measuredMemoryPressure && warningQuiet)
	{
		currentState = State::Recovering;
		warningActive = false;
		recoveringSince = now;
	}
	else if(currentState == State::Recovering && healthy && recoveringSince && now - *recoveringSince >= policy.recoveryDuration)
	{
		currentState = State::Normal;
		currentReason = Reason::None;
		recoveringSince.reset();
	}
	previousMode = mode;
	if(before != currentState)
		++transitionEpoch;
	return before != currentState;
}

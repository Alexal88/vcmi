/*
 * RenderingQuality.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string_view>

/// Frame-boundary policy; inputs describe this process and the rendering thread only.
class RenderingQuality
{
public:
	using Clock = std::chrono::steady_clock;
	enum class Mode { Auto, Full, Economy };
	enum class State { Normal, Constrained, Recovering };
	enum class MemoryCondition { Unknown, Normal, Pressure };
	enum class Reason { None, Memory, Render, Both, Manual };

	struct MemoryInput
	{
		MemoryCondition condition = MemoryCondition::Unknown;
		Clock::time_point sampledAt{};
		uint64_t warningEpoch = 0;
	};

	struct RenderWorkInput
	{
		std::optional<std::chrono::nanoseconds> threadCpuWork;
		std::chrono::nanoseconds frameBudget{};
		Clock::time_point sampledAt{};
	};

	/// Version 1 tuning values; no value represents an OS memory limit.
	struct Policy
	{
		std::chrono::milliseconds maximumSampleAge{1000};
		std::chrono::milliseconds overloadDuration{500};
		size_t minimumOverloadSamples = 8;
		std::chrono::milliseconds healthyDuration{3000};
		std::chrono::milliseconds warningQuietDuration{30000};
		std::chrono::milliseconds recoveryDuration{3000};
	};

	RenderingQuality();
	explicit RenderingQuality(Policy policy);
	bool update(Mode mode, const MemoryInput & memory, const RenderWorkInput & render, Clock::time_point now);
	bool constrained() const { return currentState == State::Constrained; }
	State state() const { return currentState; }
	Reason reason() const { return currentReason; }
	Mode mode() const { return previousMode; }
	uint64_t epoch() const { return transitionEpoch; }
	static Mode parseMode(std::string_view value);
	/// Unsupported thread clocks return unknown. Wall/process CPU clocks are not substitutes.
	static std::optional<std::chrono::nanoseconds> threadCpuTime();

private:
	Policy policy;
	State currentState = State::Normal;
	Reason currentReason = Reason::None;
	Mode previousMode = Mode::Auto;
	uint64_t transitionEpoch = 0;
	uint64_t lastWarningEpoch = 0;
	bool measuredMemoryPressure = false;
	bool warningActive = false;
	std::optional<Clock::time_point> lastWarning;
	std::optional<Clock::time_point> lastMemorySample;
	std::optional<Clock::time_point> lastRenderSample;
	std::optional<Clock::time_point> renderWindowStarted;
	std::optional<Clock::time_point> healthySince;
	std::optional<Clock::time_point> recoveringSince;
	struct RenderBucket
	{
		Clock::time_point first;
		Clock::time_point last;
		size_t samples = 0;
		size_t overBudget = 0;
		long double work = 0;
		long double budget = 0;
	};
	std::deque<RenderBucket> renderWindow;
};

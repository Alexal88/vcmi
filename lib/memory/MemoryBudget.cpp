/*
 * MemoryBudget.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "MemoryBudget.h"
#include "../ScopeGuard.h"

#include <limits>
#include <utility>

#ifdef VCMI_APPLE
#include <mach/mach.h>
#include <mach/task_info.h>
#endif
#ifdef VCMI_IOS
#include <os/proc.h>
#endif

namespace
{
bool known(const MemoryMeasurement & measurement)
{
	return measurement.bytes.has_value() && measurement.source != MemorySource::Unknown;
}

MemorySampleState sampleState(const ProcessMemorySample & sample,
	std::chrono::steady_clock::time_point now, std::chrono::milliseconds maximumAge)
{
	if((!known(sample.footprint) && !known(sample.headroom)) || sample.sampledAt > now)
		return MemorySampleState::Unknown;
	return now - sample.sampledAt > maximumAge ? MemorySampleState::Stale : MemorySampleState::Valid;
}

uint64_t saturatingAdd(uint64_t left, uint64_t right)
{
	return right > std::numeric_limits<uint64_t>::max() - left ? std::numeric_limits<uint64_t>::max() : left + right;
}

ProcessMemorySample sampleNativeHeadroom()
{
	ProcessMemorySample sample;
#ifdef VCMI_IOS
	if(__builtin_available(iOS 13.0, *))
		sample.headroom = {os_proc_available_memory(), MemorySource::IOSProcessAvailableMemory};
#endif
	sample.sampledAt = std::chrono::steady_clock::now();
	return sample;
}
}

struct MemoryBudget::State
{
	std::mutex mutex;
	uint64_t pendingBytes = 0;
	uint64_t reservationEpoch = 0;
	uint64_t warningEpoch = 0;
	bool pressureWarning = false;
};

MemoryReclaimer::MemoryReclaimer(Callback callback) : callback(std::move(callback))
{
	if(!this->callback)
		throw std::invalid_argument("Memory reclaimer requires a callback");
}

void MemoryReclaimer::notifyReclaimableChange()
{
	std::lock_guard lock(mutex);
	++generation;
}

uint64_t MemoryReclaimer::reclaim(uint64_t requestedBytes, uint64_t warningEpoch)
{
	uint64_t startedGeneration;
	{
		std::lock_guard lock(mutex);
		if(active || (empty && emptyGeneration == generation && emptyWarningEpoch == warningEpoch))
			return 0;
		active = true;
		startedGeneration = generation;
	}
	auto reset = vstd::makeScopeGuard([this]
	{
		std::lock_guard lock(mutex);
		active = false;
	});
	const uint64_t released = callback(requestedBytes);
	{
		std::lock_guard lock(mutex);
		empty = released == 0;
		emptyGeneration = startedGeneration;
		emptyWarningEpoch = warningEpoch;
	}
	return released;
}

MemoryBudget::Reservation::Reservation(std::shared_ptr<State> state, uint64_t bytes, MemoryAdmission result)
	: state(std::move(state)), bytes(bytes), result(result)
{
}

MemoryBudget::Reservation::Reservation(Reservation && other) noexcept
	: state(std::move(other.state)), bytes(std::exchange(other.bytes, 0)), result(std::exchange(other.result, MemoryAdmission::Denied))
{
}

MemoryBudget::Reservation & MemoryBudget::Reservation::operator=(Reservation && other) noexcept
{
	if(this != &other)
	{
		release();
		state = std::move(other.state);
		bytes = std::exchange(other.bytes, 0);
		result = std::exchange(other.result, MemoryAdmission::Denied);
	}
	return *this;
}

MemoryBudget::Reservation::~Reservation()
{
	release();
}

void MemoryBudget::Reservation::release()
{
	if(state && bytes)
	{
		std::lock_guard lock(state->mutex);
		assert(state->pendingBytes >= bytes);
		state->pendingBytes -= bytes;
		++state->reservationEpoch;
	}
	state.reset();
	bytes = 0;
	result = MemoryAdmission::Denied;
}

MemoryBudget::MemoryBudget()
	: MemoryBudget(sampleProcess, [] { return std::chrono::steady_clock::now(); }, std::chrono::seconds(1))
{
	nativeAdmission = true;
}

MemoryBudget::MemoryBudget(Provider provider, Clock clock, std::chrono::milliseconds maximumAge, uint64_t safetyMargin)
	: provider(std::move(provider)), clock(std::move(clock)), maximumAge(maximumAge), safetyMargin(safetyMargin), state(std::make_shared<State>())
{
	if(!this->provider || !this->clock || maximumAge.count() < 0)
		throw std::invalid_argument("Memory budget requires a provider, clock and nonnegative sample lifetime");
}

MemoryBudget & MemoryBudget::instance()
{
	static MemoryBudget budget;
	return budget;
}

ProcessMemorySample MemoryBudget::sampleProcess()
{
	auto sample = sampleNativeHeadroom();
#ifdef VCMI_APPLE
	task_vm_info_data_t info{};
	mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
	if(task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS
		&& count >= TASK_VM_INFO_REV1_COUNT)
		sample.footprint = {info.phys_footprint, MemorySource::MachTaskInfo};
#endif
	sample.sampledAt = std::chrono::steady_clock::now();
	return sample;
}

ProcessMemoryObservation MemoryBudget::observe() const
{
	ProcessMemoryObservation observation;
	observation.sample = provider();
	observation.state = sampleState(observation.sample, clock(), maximumAge);
	std::lock_guard lock(state->mutex);
	observation.pendingBytes = state->pendingBytes;
	observation.pressureWarning = state->pressureWarning;
	observation.warningEpoch = state->warningEpoch;
	return observation;
}

MemoryBudget::Reservation MemoryBudget::tryReserve(uint64_t bytes)
{
	if(bytes == 0)
		return Reservation({}, 0, MemoryAdmission::Granted);

	for(int attempt = 0; attempt < 3; ++attempt)
	{
		uint64_t epoch;
		{
			std::lock_guard lock(state->mutex);
			epoch = state->reservationEpoch;
		}
		const auto sample = nativeAdmission ? sampleNativeHeadroom() : provider();
		const auto freshness = sampleState(sample, clock(), maximumAge);
		std::lock_guard lock(state->mutex);
		if(epoch != state->reservationEpoch && freshness == MemorySampleState::Valid && known(sample.headroom))
			continue;
		if(bytes > std::numeric_limits<uint64_t>::max() - state->pendingBytes)
			return {};

		auto admission = MemoryAdmission::Unknown;
		if(freshness == MemorySampleState::Valid && known(sample.headroom))
		{
			const uint64_t available = *sample.headroom.bytes > safetyMargin ? *sample.headroom.bytes - safetyMargin : 0;
			if(state->pendingBytes > available || bytes > available - state->pendingBytes)
				return {};
			admission = MemoryAdmission::Granted;
		}
		state->pendingBytes += bytes;
		++state->reservationEpoch;
		return Reservation(state, bytes, admission);
	}
	return {};
}

void MemoryBudget::notifyPressureWarning()
{
	std::lock_guard lock(state->mutex);
	++state->warningEpoch;
	state->pressureWarning = true;
}

void MemoryBudget::acknowledgePressureWarning(uint64_t warningEpoch)
{
	std::lock_guard lock(state->mutex);
	if(state->warningEpoch == warningEpoch)
		state->pressureWarning = false;
}

uint64_t MemoryBudget::reclaim(MemoryReclaimer & owner, uint64_t additionalBytes)
{
	const auto observation = observe();
	uint64_t deficit = 0;
	if(observation.state == MemorySampleState::Valid && known(observation.sample.headroom))
	{
		const auto projected = saturatingAdd(saturatingAdd(observation.pendingBytes, additionalBytes), safetyMargin);
		if(projected > *observation.sample.headroom.bytes)
			deficit = projected - *observation.sample.headroom.bytes;
	}
	if(!deficit && !observation.pressureWarning)
		return 0;
	return owner.reclaim(deficit, observation.warningEpoch);
}

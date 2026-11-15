/*
 * MemoryBudget.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#pragma once

#include "../../Global.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>

enum class MemorySource
{
	Unknown,
	MachTaskInfo,
	IOSProcessAvailableMemory,
	Injected
};

struct DLL_LINKAGE MemoryMeasurement
{
	std::optional<uint64_t> bytes;
	MemorySource source = MemorySource::Unknown;
};

struct DLL_LINKAGE ProcessMemorySample
{
	MemoryMeasurement footprint;
	MemoryMeasurement headroom;
	std::chrono::steady_clock::time_point sampledAt{};
};

enum class MemorySampleState { Unknown, Valid, Stale };
enum class MemoryAdmission { Granted, Denied, Unknown };

struct DLL_LINKAGE ProcessMemoryObservation
{
	ProcessMemorySample sample;
	MemorySampleState state = MemorySampleState::Unknown;
	uint64_t pendingBytes = 0;
	bool pressureWarning = false;
	uint64_t warningEpoch = 0;
};

/// Invoked synchronously by its owner at a thread and lifetime boundary safe for that cache.
class DLL_LINKAGE MemoryReclaimer final
{
public:
	using Callback = std::function<uint64_t(uint64_t)>;
	explicit MemoryReclaimer(Callback callback);
	/// Publishing rebuildable data or releasing a pin permits another empty scan.
	void notifyReclaimableChange();

private:
	friend class MemoryBudget;
	uint64_t reclaim(uint64_t requestedBytes, uint64_t warningEpoch);
	Callback callback;
	std::mutex mutex;
	uint64_t generation = 0;
	uint64_t emptyGeneration = 0;
	uint64_t emptyWarningEpoch = 0;
	bool empty = false;
	bool active = false;
};

/// Process-local admission evidence; reservations do not guarantee OS allocation success.
class DLL_LINKAGE MemoryBudget final
{
	struct State;
public:
	using Clock = std::function<std::chrono::steady_clock::time_point()>;
	using Provider = std::function<ProcessMemorySample()>;

	class DLL_LINKAGE Reservation final
	{
	public:
		Reservation() = default;
		Reservation(const Reservation &) = delete;
		Reservation & operator=(const Reservation &) = delete;
		Reservation(Reservation && other) noexcept;
		Reservation & operator=(Reservation && other) noexcept;
		~Reservation();
		MemoryAdmission admission() const { return result; }
	private:
		friend class MemoryBudget;
		Reservation(std::shared_ptr<State> state, uint64_t bytes, MemoryAdmission result);
		void release();
		std::shared_ptr<State> state;
		uint64_t bytes = 0;
		MemoryAdmission result = MemoryAdmission::Denied;
	};

	MemoryBudget();
	MemoryBudget(Provider provider, Clock clock, std::chrono::milliseconds maximumAge, uint64_t safetyMargin = 0);
	MemoryBudget(const MemoryBudget &) = delete;
	MemoryBudget & operator=(const MemoryBudget &) = delete;
	/// Mobile client and server consumers share this address-space instance.
	static MemoryBudget & instance();
	static ProcessMemorySample sampleProcess();
	ProcessMemoryObservation observe() const;
	/// Unknown preserves legacy allocation paths while accounting pending bytes; it is not known-safe admission.
	Reservation tryReserve(uint64_t bytes);
	void notifyPressureWarning();
	/// Acknowledging an older warning must not clear a new notification.
	void acknowledgePressureWarning(uint64_t warningEpoch);
	/// Runs outside budget/reclaimer locks. The caller must hold any required owner lock
	/// (e.g. renderer interfaceMutex); callbacks must not acquire locks in reverse order.
	/// Zero requested bytes denotes a warning with unknown headroom.
	uint64_t reclaim(MemoryReclaimer & owner, uint64_t additionalBytes = 0);

private:
	Provider provider;
	Clock clock;
	std::chrono::milliseconds maximumAge;
	uint64_t safetyMargin;
	std::shared_ptr<State> state;
	bool nativeAdmission = false;
};

/*
 * PathfindingAllocator.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#pragma once

#include "../../../lib/memory/MemoryBudget.h"
#include <tbb/cache_aligned_allocator.h>
#include <limits>
#include <memory>

namespace NK2AI
{
template<typename T>
class PathfindingAllocator
{
public:
	using value_type = T;
	using propagate_on_container_swap = std::true_type;
	MemoryBudget * budget;
	PathfindingAllocator() : budget(&MemoryBudget::instance()) {}
	explicit PathfindingAllocator(MemoryBudget & budget) : budget(&budget) {}
	template<typename U> PathfindingAllocator(const PathfindingAllocator<U> & other) : budget(other.budget) {}
	T * allocate(size_t count)
	{
		if(count > std::numeric_limits<size_t>::max() / sizeof(T))
			throw std::bad_array_new_length();
		auto reservation = budget->tryReserve(count * sizeof(T));
		if(reservation.admission() == MemoryAdmission::Denied)
			throw std::bad_alloc();
		return tbb::cache_aligned_allocator<T>{}.allocate(count);
	}
	void deallocate(T * memory, size_t count) noexcept { tbb::cache_aligned_allocator<T>{}.deallocate(memory, count); }
	template<typename U> bool operator==(const PathfindingAllocator<U> & other) const noexcept { return budget == other.budget; }
};

}

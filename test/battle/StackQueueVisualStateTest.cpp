#include "StdInc.h"

#include "../../client/battle/StackQueue.h"

TEST(StackQueueVisualStateTest, RedrawOnlyWhenVisibleSlotChanges)
{
	battle::QueueVisualState slot;
	slot.unitID = 17;
	slot.creatureIcon = 43;
	slot.amount = "125";
	EXPECT_TRUE(slot.requiresRedraw(std::nullopt));
	EXPECT_FALSE(slot.requiresRedraw(slot));

	auto next = slot;
	next.waited = true;
	EXPECT_TRUE(next.requiresRedraw(slot));
	next = slot;
	next.amount = "124";
	EXPECT_TRUE(next.requiresRedraw(slot));
	next = slot;
	next.creatureIcon = 58;
	EXPECT_TRUE(next.requiresRedraw(slot));
}

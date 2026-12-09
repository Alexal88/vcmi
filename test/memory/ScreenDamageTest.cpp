#include "StdInc.h"
#include "clientsdl3/render/ScreenDamage.h"

TEST(ScreenDamageTest, StagedPixelsOutliveSurfaceChangesAndSkipPadding)
{
	ScreenDamage damage;
	damage.setBounds(Rect(0, 0, 2, 2));
	std::array<uint8_t, 6> source{1, 2, 0, 3, 4, 0};
	StagedScreenUpload upload;
	bool ready = false;
	ASSERT_TRUE(stageScreenUpload(damage, source.data(), 3, 1, upload, ready));
	ASSERT_TRUE(ready);
	source.fill(0);
	EXPECT_EQ(upload.pitch, 2);
	EXPECT_EQ(upload.pixels, (std::vector<uint8_t>{1, 2, 3, 4}));
}

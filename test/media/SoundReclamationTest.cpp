/*
 * SoundReclamationTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"

#include "media/CSoundHandler.h"
#include "lib/filesystem/CMemoryBuffer.h"
#include "lib/filesystem/Filesystem.h"

#ifdef VCMI_SDL3
#include <SDL3/SDL.h>
#else
#include <SDL.h>
#include <thread>
#endif

namespace
{
std::vector<ui8> wave(size_t frames = 441000)
{
	std::vector<ui8> result;
	auto text = [&](const char * value) { result.insert(result.end(), value, value + 4); };
	auto number = [&](uint32_t value, int bytes)
	{
		for(int byte = 0; byte != bytes; ++byte)
			result.push_back(static_cast<ui8>(value >> (byte * 8)));
	};
	text("RIFF"); number(36 + frames * 4, 4); text("WAVE");
	text("fmt "); number(16, 4); number(1, 2); number(2, 2);
	number(44100, 4); number(176400, 4); number(4, 2); number(16, 2);
	text("data"); number(frames * 4, 4);
	result.resize(44 + frames * 4);
	return result;
}

class SoundResources : public ISimpleResourceLoader
{
public:
	std::map<ResourcePath, std::vector<ui8>> sounds;
	mutable int reads = 0;
	std::unique_ptr<CInputStream> load(const ResourcePath & path) const override
	{
		++reads;
		const auto & bytes = sounds.at(path);
		auto stream = std::make_unique<CMemoryBuffer>();
		stream->write(bytes.data(), bytes.size());
		stream->seek(0);
		return stream;
	}
	bool existsResource(const ResourcePath & path) const override { return sounds.contains(path); }
	std::string getMountPoint() const override { return "SOUNDS/"; }
	bool updateFilteredFiles(std::function<bool(const std::string &)>) override { return false; }
	std::unordered_set<ResourcePath> getFilteredFiles(std::function<bool(const ResourcePath &)> filter) const override
	{
		std::unordered_set<ResourcePath> result;
		for(const auto & [path, bytes] : sounds)
			if(filter(path))
				result.insert(path);
		return result;
	}
	std::string getFullFileURI(const ResourcePath & path) const override { return path.getOriginalName(); }
	std::time_t getLastWriteTime(const ResourcePath &) const override { return 0; }
};

class SoundReclamationTest : public ::testing::Test
{
protected:
	const AudioPath path = AudioPath::builtin("p10/reuse.wav");
	SoundResources * resources = nullptr;
	std::unique_ptr<CSoundHandler> sound;
	MemoryBudget budget;

	void complete(int channel)
	{
		sound->stopSound(channel);
		// Standalone owners have no ENGINE route; simulate the backend completion notification.
		sound->soundFinishedCallback(channel);
	}

	uint64_t reclaim()
	{
		budget.notifyPressureWarning();
		return sound->reclaimMemory(budget);
	}

	void SetUp() override
	{
#ifdef VCMI_SDL3
		ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_AUDIO));
#else
		ASSERT_EQ(SDL_InitSubSystem(SDL_INIT_AUDIO), 0);
#endif
		auto loader = std::make_unique<SoundResources>();
		resources = loader.get();
		resources->sounds[path.addPrefix("SOUNDS/")] = wave();
		CResourceHandler::addFilesystem("initial", "p10-sound-test", std::move(loader));
		sound = std::make_unique<CSoundHandler>();
	}

	void TearDown() override
	{
		sound.reset();
		CResourceHandler::removeFilesystem("initial", "p10-sound-test");
		SDL_QuitSubSystem(SDL_INIT_AUDIO);
	}
};

TEST_F(SoundReclamationTest, RepeatedPathPlaybackReusesDecodedBuffer)
{
	ASSERT_GE(sound->playSound(path), 0);
	ASSERT_GE(sound->playSound(path), 0);
	EXPECT_EQ(resources->reads, 1);
}

TEST_F(SoundReclamationTest, DurationLookupAndPlaybackShareDecodedBuffer)
{
	EXPECT_EQ(sound->getSoundDurationMilliseconds(path), 10000);
	ASSERT_GE(sound->playSound(path), 0);
	EXPECT_EQ(resources->reads, 1);
}

TEST_F(SoundReclamationTest, CompletedSoundIsReusedUntilPressureEvictsIt)
{
	const int channel = sound->playSound(path);
	ASSERT_GE(channel, 0);
	complete(channel);
	const int replay = sound->playSound(path);
	ASSERT_GE(replay, 0);
	EXPECT_EQ(resources->reads, 1);
	complete(replay);
	EXPECT_GT(reclaim(), 0);
	EXPECT_EQ(reclaim(), 0);
	ASSERT_GE(sound->playSound(path), 0);
	EXPECT_EQ(resources->reads, 2);
}

TEST_F(SoundReclamationTest, ActivePausedAndLoopingPlaybackRemainsPinned)
{
	const int channel = sound->playSoundLooped(path);
	ASSERT_GE(channel, 0);
	EXPECT_EQ(reclaim(), 0);
	sound->pauseSound(channel);
	EXPECT_EQ(reclaim(), 0);
	sound->resumeSound(channel);
	EXPECT_EQ(reclaim(), 0);
	ASSERT_GE(sound->playSound(path), 0);
	EXPECT_EQ(resources->reads, 1);
}

TEST_F(SoundReclamationTest, CompletionOnAudioThreadPermitsPreviouslyEmptyReclaimer)
{
	const int channel = sound->playSound(path);
	ASSERT_GE(channel, 0);
	budget.notifyPressureWarning();
	EXPECT_EQ(sound->reclaimMemory(budget), 0);
	sound->stopSound(channel);
	std::thread completion([&] { sound->soundFinishedCallback(channel); });
	completion.join();
	EXPECT_GT(sound->reclaimMemory(budget), 0);
	EXPECT_EQ(sound->reclaimMemory(budget), 0);
}

TEST_F(SoundReclamationTest, IdleRetentionIsBoundedAcrossDistinctSounds)
{
	const AudioPath first = AudioPath::builtin("p10/bounded-000.wav");
	for(int index = 0; index != 16; ++index)
	{
		const auto candidate = AudioPath::builtin("p10/bounded-00" + std::to_string(index) + ".wav");
		resources->sounds[candidate.addPrefix("SOUNDS/")] = wave();
		const int channel = sound->playSound(candidate);
		ASSERT_GE(channel, 0);
		complete(channel);
	}
	const int reads = resources->reads;
	ASSERT_GE(sound->playSound(first), 0);
	EXPECT_EQ(resources->reads, reads + 1);
}

TEST_F(SoundReclamationTest, FailedDecodeDoesNotPoisonLaterPlayback)
{
	resources->sounds[path.addPrefix("SOUNDS/")] = {'b', 'a', 'd'};
	EXPECT_EQ(sound->playSound(path), -1);
	resources->sounds[path.addPrefix("SOUNDS/")] = wave();
	ASSERT_GE(sound->playSound(path), 0);
	ASSERT_GE(sound->playSound(path), 0);
	EXPECT_EQ(resources->reads, 2);
}

TEST_F(SoundReclamationTest, FailedChannelStartLeavesNoPlaybackPin)
{
	std::vector<int> active;
	for(int attempt = 0; attempt != 64; ++attempt)
	{
		const int channel = sound->playSoundLooped(path);
		if(channel < 0)
			break;
		active.push_back(channel);
	}
	ASSERT_FALSE(active.empty());
	ASSERT_LT(active.size(), 64);
	const auto other = AudioPath::builtin("p10/channel-failure.wav");
	resources->sounds[other.addPrefix("SOUNDS/")] = wave();
	EXPECT_EQ(sound->playSound(other), -1);
	EXPECT_GT(reclaim(), 0);
	for(int channel : active)
		complete(channel);
	ASSERT_GE(sound->playSound(other), 0);
	EXPECT_EQ(resources->reads, 3);
}

TEST_F(SoundReclamationTest, BufferLargerThanIdleLimitStillReusesActivePin)
{
	resources->sounds[path.addPrefix("SOUNDS/")] = wave(5000000);
	const int first = sound->playSoundLooped(path);
	const int second = sound->playSound(path);
	ASSERT_GE(first, 0);
	ASSERT_GE(second, 0);
	EXPECT_EQ(resources->reads, 1);
	EXPECT_EQ(reclaim(), 0);
	complete(first);
	complete(second);
	EXPECT_GT(reclaim(), 0);
	ASSERT_GE(sound->playSound(path), 0);
	EXPECT_EQ(resources->reads, 2);
}

TEST_F(SoundReclamationTest, AlreadyCompletedCallbackCanStartAnotherSound)
{
	bool called = false;
	sound->setCallback(-1, [&]
	{
		called = true;
		EXPECT_GE(sound->playSound(path), 0);
	});
	EXPECT_TRUE(called);
}

TEST_F(SoundReclamationTest, ShutdownReleasesPlayingAndCompletedBuffers)
{
	ASSERT_GE(sound->playSoundLooped(path), 0);
	const int channel = sound->playSound(path);
	ASSERT_GE(channel, 0);
	complete(channel);
	sound.reset();
	sound = std::make_unique<CSoundHandler>();
	ASSERT_GE(sound->playSound(path), 0);
	EXPECT_EQ(resources->reads, 2);
}
}

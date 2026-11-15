/*
 * CSoundHandler.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "CAudioBase.h"
#include "ISoundPlayer.h"

#include "lib/CConfigHandler.h"
#include "lib/memory/MemoryBudget.h"

#include <thread>

struct Mix_Chunk;

class CSoundHandler final : public CAudioBase, public ISoundPlayer
{
private:
	struct MixChunkDeleter
	{
		void operator ()(Mix_Chunk *);
	};
	using MixChunkPtr = std::shared_ptr<Mix_Chunk>;

	//update volume on configuration change
	SettingsListener listener;
	void onVolumeChange(const JsonNode & volumeNode);

	struct CachedChunk
	{
		std::weak_ptr<Mix_Chunk> decoded;
		MixChunkPtr retained;
		uint64_t bytes = 0;
	};

	static constexpr uint64_t MAX_RETAINED_PCM_BYTES = 16 * 1024 * 1024;
	static constexpr size_t MAX_RETAINED_SOUNDS = 128;
	std::map<AudioPath, CachedChunk> soundChunks;
	uint64_t retainedBytes = 0;
	size_t retainedSounds = 0;
	std::map<int, MixChunkPtr> playingChunks;
	struct FinishedChunk
	{
		MixChunkPtr chunk;
	};
	struct CompletionState
	{
		std::mutex mutexCache;
		std::mutex mutex;
		std::vector<FinishedChunk> chunks;
		MemoryReclaimer reclaimer;
		explicit CompletionState(MemoryReclaimer::Callback callback) : reclaimer(std::move(callback)) {}
	};
	std::shared_ptr<CompletionState> completion = std::make_shared<CompletionState>([this](uint64_t bytes) { return releaseUnusedChunks(bytes); });
	const std::thread::id ownerThread = std::this_thread::get_id();

	static uint64_t chunkBytes(const MixChunkPtr & chunk);
	static uint64_t drainFinishedChunks(CompletionState & state);
	uint64_t collectFinishedChunks();
	uint64_t releaseUnusedChunks(uint64_t requestedBytes);

	MixChunkPtr getSoundChunk(const AudioPath & sound);
	MixChunkPtr getSoundChunkCached(const AudioPath & sound);
	MixChunkPtr getSoundChunk(std::pair<std::unique_ptr<ui8[]>, si64> & data);

	/// have entry for every currently active channel
	/// vector will be empty if callback was not set
	std::map<int, std::vector<std::function<void()>>> callbacks;

	/// Protects channel pins, completion queue and callbacks shared with the audio thread.
	std::mutex mutexCallbacks;

	int ambientDistToVolume(int distance) const;
	void ambientStopSound(const AudioPath & soundId);
	void updateChannelVolume(int channel);

	const JsonNode ambientConfig;

	std::mutex mutex;
	std::map<AudioPath, int> ambientChannels;
	std::map<int, int> channelVolumes;
	int volume = 0;

	void storeChunk(int channel, MixChunkPtr chunk);
	int playSoundImpl(const AudioPath & sound, int repeats);

public:
	CSoundHandler();
	~CSoundHandler();

	ui32 getVolume() const final;
	void setVolume(ui32 percent) final;
	void setChannelVolume(int channel, ui32 percent);

	uint64_t reclaimMemory(MemoryBudget & budget) final;

	// Sounds
	uint32_t getSoundDurationMilliseconds(const AudioPath & sound) final;
	int playSound(soundBase::soundID soundID) final;
	int playSound(const AudioPath & sound) final;
	int playSoundLooped(const AudioPath & sound) final;
	int playSound(std::pair<std::unique_ptr<ui8[]>, si64> & data) final;
	int playSoundFromSet(std::vector<soundBase::soundID> & sound_vec) final;
	void stopSound(int handler) final;
	void pauseSound(int handler) final;
	void resumeSound(int handler) final;

	void setCallback(int channel, std::function<void()> function) final;
	void resetCallback(int channel) final;
	void soundFinishedCallback(int channel) final;

	int ambientGetRange() const final;
	void ambientUpdateChannels(std::map<AudioPath, int> currentSounds) final;
	void ambientStopAllChannels() final;
};

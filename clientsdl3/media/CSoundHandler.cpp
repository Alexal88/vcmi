/*
 * CMusicHandler.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CSoundHandler.h"

#include "GameEngine.h"

#include "lib/filesystem/Filesystem.h"
#include "lib/CRandomGenerator.h"

#include <limits>

#include <SDL3_mixer/SDL_mixer.h>

#define VCMI_SOUND_NAME(x)
#define VCMI_SOUND_FILE(y) #y,

// sounds mapped to soundBase enum
static const std::string soundsList[] = {
	"", // invalid
	"", // todo
	VCMI_SOUND_LIST
};
#undef VCMI_SOUND_NAME
#undef VCMI_SOUND_FILE

void CSoundHandler::onVolumeChange(const JsonNode & volumeNode)
{
	setVolume(volumeNode.Integer());
}

/// SDL2_mixer defaulted to 8 mixing channels, keep that as fallback
static constexpr int DEFAULT_CHANNELS_COUNT = 8;

CSoundHandler::CSoundHandler():
	listener(settings.listen["general"]["sound"]),
	ambientConfig(JsonPath::builtin("config/ambientSounds.json"))
{
	listener(std::bind(&CSoundHandler::onVolumeChange, this, _1));

	if(isInitialized())
	{
		if(ambientConfig["allocateChannels"].isNumber())
			allocateChannels(ambientConfig["allocateChannels"].Integer());
		else
			allocateChannels(DEFAULT_CHANNELS_COUNT);
	}
}

void CSoundHandler::allocateChannels(int count)
{
	for(int channel = 0; channel < count; ++channel)
	{
		MIX_Track * track = MIX_CreateTrack(getMixer());

		if(track == nullptr)
		{
			logGlobal->error("Unable to create mixer track: %s", SDL_GetError());
			break;
		}

		// track index is passed as userdata so that the callback knows the channel it belongs to
		MIX_SetTrackStoppedCallback(track, [](void * userdata, MIX_Track *)
		{
			// It is possible for this code to be executed during ENGINE destruction.
			// In this scenario, ENGINE is already nullptr, but ~CSoundHandler is still running
			if (ENGINE)
				ENGINE->sound().soundFinishedCallback(static_cast<int>(reinterpret_cast<intptr_t>(userdata)));
		}, reinterpret_cast<void *>(static_cast<intptr_t>(channel)));

		channels.push_back(track);
	}
}

MIX_Track * CSoundHandler::getChannel(int channel) const
{
	if(channel < 0 || channel >= static_cast<int>(channels.size()))
		return nullptr;

	return channels[channel];
}

int CSoundHandler::findFreeChannel() const
{
	for(int channel = 0; channel < static_cast<int>(channels.size()); ++channel)
		if(!MIX_TrackPlaying(channels[channel]) && !MIX_TrackPaused(channels[channel]))
			return channel;

	return -1;
}

void CSoundHandler::MixChunkDeleter::operator()(MIX_Audio * ptr)
{
	MIX_DestroyAudio(ptr);
}

CSoundHandler::~CSoundHandler()
{
	auto state = completion;
	std::lock_guard lock(state->mutexCache);
	if(isInitialized())
	{
		for(auto * track : channels)
		{
			MIX_SetTrackStoppedCallback(track, nullptr, nullptr);
			MIX_StopTrack(track, 0);
			MIX_DestroyTrack(track);
		}
		channels.clear();

		soundChunks.clear();
		playingChunks.clear();
		state->chunks.clear();
	}
	completion.reset();
}

uint64_t CSoundHandler::chunkBytes(const MixChunkPtr & chunk)
{
	SDL_AudioSpec spec{};
	const auto frames = MIX_GetAudioDuration(chunk.get());
	if(frames < 0 || !MIX_GetAudioFormat(chunk.get(), &spec) || spec.channels <= 0)
		return 0;
	const uint64_t frameBytes = SDL_AUDIO_FRAMESIZE(spec);
	if(!frameBytes || static_cast<uint64_t>(frames) > std::numeric_limits<uint64_t>::max() / frameBytes)
		return 0;
	return static_cast<uint64_t>(frames) * frameBytes;
}

uint64_t CSoundHandler::drainFinishedChunks(CompletionState & state)
{
	std::vector<FinishedChunk> completed;
	{
		std::lock_guard lock(state.mutex);
		completed.swap(state.chunks);
	}
	uint64_t released = 0;
	for(auto & finished : completed)
	{
		auto & chunk = finished.chunk;
		if(!MIX_TrackPlaying(finished.track) && !MIX_TrackPaused(finished.track)
			&& MIX_GetTrackAudio(finished.track) == chunk.get())
			MIX_SetTrackAudio(finished.track, nullptr);
		if(chunk.use_count() == 1)
			released += chunkBytes(chunk);
		chunk.reset();
	}
	if(!completed.empty())
		state.reclaimer.notifyReclaimableChange();
	return released;
}

uint64_t CSoundHandler::collectFinishedChunks()
{
	const uint64_t released = drainFinishedChunks(*completion);
	std::erase_if(soundChunks, [](const auto & entry) { return entry.second.decoded.expired(); });
	return released;
}

uint64_t CSoundHandler::releaseUnusedChunks(uint64_t requestedBytes)
{
	std::lock_guard lock(completion->mutexCache);
	uint64_t released = collectFinishedChunks();
	for(auto it = soundChunks.begin(); it != soundChunks.end() && (!requestedBytes || released < requestedBytes);)
	{
		const auto & entry = it->second;
		if(entry.retained && entry.retained.use_count() == 1)
		{
			released += entry.bytes;
			retainedBytes -= entry.bytes;
			--retainedSounds;
			it = soundChunks.erase(it);
		}
		else
			++it;
	}
	return released;
}

uint64_t CSoundHandler::reclaimMemory(MemoryBudget & budget)
{
	assert(std::this_thread::get_id() == ownerThread);
	return budget.reclaim(completion->reclaimer);
}

CSoundHandler::MixChunkPtr CSoundHandler::getSoundChunkCached(const AudioPath & sound)
{
	collectFinishedChunks();
	if(auto it = soundChunks.find(sound); it != soundChunks.end())
		if(auto chunk = it->second.decoded.lock())
			return chunk;

	auto chunk = getSoundChunk(sound);
	if(!chunk)
		return {};

	const uint64_t bytes = chunkBytes(chunk);
	if(bytes && bytes <= MAX_RETAINED_PCM_BYTES)
	{
		for(auto it = soundChunks.begin(); it != soundChunks.end()
			&& (retainedBytes > MAX_RETAINED_PCM_BYTES - bytes || retainedSounds >= MAX_RETAINED_SOUNDS);)
		{
			const auto & entry = it->second;
			if(entry.retained && entry.retained.use_count() == 1)
			{
				retainedBytes -= entry.bytes;
				--retainedSounds;
				it = soundChunks.erase(it);
			}
			else
				++it;
		}
	}

	CachedChunk entry{chunk, {}, bytes};
	if(bytes && bytes <= MAX_RETAINED_PCM_BYTES && retainedBytes <= MAX_RETAINED_PCM_BYTES - bytes
		&& retainedSounds < MAX_RETAINED_SOUNDS)
	{
		entry.retained = chunk;
		retainedBytes += bytes;
		++retainedSounds;
	}
	soundChunks.emplace(sound, std::move(entry));
	completion->reclaimer.notifyReclaimableChange();
	return chunk;
}

// Allocate an SDL chunk and cache it.
CSoundHandler::MixChunkPtr CSoundHandler::getSoundChunk(const AudioPath & sound)
{
	try
	{
		auto data = CResourceHandler::get()->load(sound.addPrefix("SOUNDS/"))->readAll();
		SDL_IOStream * ops = SDL_IOFromMem(data.first.get(), data.second);
		// predecode, since the backing memory is released as soon as this method returns
		MIX_Audio * chunk = MIX_LoadAudio_IO(getMixer(), ops, true, true); // will free ops
		return chunk ? MixChunkPtr(chunk, MixChunkDeleter{}) : MixChunkPtr{};
	}
	catch(std::exception & e)
	{
		logGlobal->warn("Cannot get sound %s chunk: %s", sound.getOriginalName(), e.what());
		return nullptr;
	}
}

CSoundHandler::MixChunkPtr CSoundHandler::getSoundChunk(std::pair<std::unique_ptr<ui8[]>, si64> & data)
{
	try
	{
		SDL_IOStream * ops = SDL_IOFromMem(data.first.get(), data.second);
		MIX_Audio * chunk = MIX_LoadAudio_IO(getMixer(), ops, true, true); // will free ops
		return chunk ? MixChunkPtr(chunk, MixChunkDeleter{}) : MixChunkPtr{};
	}
	catch(std::exception & e)
	{
		logGlobal->warn("Cannot get sound chunk: %s", e.what());
		return nullptr;
	}
}

int CSoundHandler::ambientDistToVolume(int distance) const
{
	const auto & distancesVector = ambientConfig["distances"].Vector();

	if(distance >= distancesVector.size())
		return 0;

	int volumeByDistance = static_cast<int>(distancesVector[distance].Integer());
	return volumeByDistance * ambientConfig["volume"].Integer() / 100;
}

void CSoundHandler::ambientStopSound(const AudioPath & soundId)
{
	stopSound(ambientChannels[soundId]);
	setChannelVolume(ambientChannels[soundId], volume);
}

uint32_t CSoundHandler::getSoundDurationMilliseconds(const AudioPath & sound)
{
	if(!isInitialized() || sound.empty())
		return 0;

	auto resourcePath = sound.addPrefix("SOUNDS/");

	if(!CResourceHandler::get()->existsResource(resourcePath))
		return 0;

	std::lock_guard lock(completion->mutexCache);
	auto chunk = getSoundChunkCached(sound);
	SDL_AudioSpec spec{};
	const auto frames = chunk ? MIX_GetAudioDuration(chunk.get()) : -1;
	return frames >= 0 && MIX_GetAudioFormat(chunk.get(), &spec) ? MIX_FramesToMS(spec.freq, frames) : 0;
}

// Plays a sound, and return its channel so we can fade it out later
int CSoundHandler::playSound(soundBase::soundID soundID)
{
	assert(soundID < soundBase::sound_after_last);
	auto sound = AudioPath::builtin(soundsList[soundID]);
	logGlobal->trace("Attempt to play sound %d with file name %s with cache", soundID, sound.getOriginalName());

	return playSoundImpl(sound, 0);
}

int CSoundHandler::playSoundLooped(const AudioPath & sound)
{
	return playSoundImpl(sound, -1);
}

int CSoundHandler::playSound(const AudioPath & sound)
{
	return playSoundImpl(sound, 0);
}

int CSoundHandler::playSoundImpl(const AudioPath & sound, int repeats)
{
	std::lock_guard lock(completion->mutexCache);
	if(!isInitialized() || sound.empty())
		return -1;

	int channel;
	auto chunkPtr = getSoundChunkCached(sound);
	auto * chunk = chunkPtr.get();

	if(chunk)
	{
		channel = playChunk(chunk, repeats);
		if(channel == -1)
		{
			logGlobal->error("Unable to play sound file %s , error %s", sound.getOriginalName(), SDL_GetError());
		}
		else
		{
			storeChunk(channel, chunkPtr);
			if(!MIX_TrackPlaying(getChannel(channel)))
				soundFinishedCallback(channel);
		}
	}
	else
		channel = -1;

	return channel;
}

/// Assigns the chunk to a free track and starts it, emulating Mix_PlayChannel(-1, ...)
int CSoundHandler::playChunk(MIX_Audio * chunk, int repeats)
{
	int channel = findFreeChannel();

	if(channel == -1)
	{
		SDL_SetError("No free mixer track available");
		return -1;
	}

	MIX_Track * track = channels[channel];

	if(!MIX_SetTrackAudio(track, chunk))
		return -1;

	SDL_PropertiesID options = SDL_CreateProperties();
	if(!options)
	{
		MIX_SetTrackAudio(track, nullptr);
		return -1;
	}
	SDL_SetNumberProperty(options, MIX_PROP_PLAY_LOOPS_NUMBER, repeats);
	bool started = MIX_PlayTrack(track, options);
	SDL_DestroyProperties(options);

	if(!started)
	{
		MIX_SetTrackAudio(track, nullptr);
		return -1;
	}

	return channel;
}

void CSoundHandler::storeChunk(int channel, MixChunkPtr chunk)
{
	std::scoped_lock lockGuard(mutexCallbacks);
	playingChunks[channel] = std::move(chunk);
	callbacks[channel] = {};
}

int CSoundHandler::playSound(std::pair<std::unique_ptr<ui8[]>, si64> & data)
{
	std::lock_guard lock(completion->mutexCache);
	if(!isInitialized())
		return -1;
	collectFinishedChunks();
	int channel = -1;
	auto chunk = getSoundChunk(data);
	if(chunk)
	{
		channel = playChunk(chunk.get(), 0);
		if(channel == -1)
		{
			logGlobal->error("Unable to play sound, error %s", SDL_GetError());
		}
		else
		{
			storeChunk(channel, chunk);
			if(!MIX_TrackPlaying(getChannel(channel)))
				soundFinishedCallback(channel);
		}
	}
	return channel;
}

// Helper. Randomly select a sound from an array and play it
int CSoundHandler::playSoundFromSet(std::vector<soundBase::soundID> & sound_vec)
{
	return playSound(*RandomGeneratorUtil::nextItem(sound_vec, CRandomGenerator::getDefault()));
}

void CSoundHandler::stopSound(int handler)
{
	std::lock_guard lock(completion->mutexCache);
	if(isInitialized() && getChannel(handler))
		MIX_StopTrack(getChannel(handler), 0);
}

void CSoundHandler::pauseSound(int handler)
{
	std::lock_guard lock(completion->mutexCache);
	if(isInitialized() && getChannel(handler))
		MIX_PauseTrack(getChannel(handler));
}

void CSoundHandler::resumeSound(int handler)
{
	std::lock_guard lock(completion->mutexCache);
	if(isInitialized() && getChannel(handler))
		MIX_ResumeTrack(getChannel(handler));
}

ui32 CSoundHandler::getVolume() const
{
	return volume;
}

// Sets the sound volume, from 0 (mute) to 100
void CSoundHandler::setVolume(ui32 percent)
{
	volume = std::min(100u, percent);

	if(isInitialized())
	{
		setChannelVolume(-1, volume);

		for(const auto & channel : channelVolumes)
			updateChannelVolume(channel.first);
	}
}

void CSoundHandler::updateChannelVolume(int channel)
{
	if(channelVolumes.count(channel))
		setChannelVolume(channel, getVolume() * channelVolumes[channel] / 100);
	else
		setChannelVolume(channel, getVolume());
}

// Sets the sound volume, from 0 (mute) to 100
void CSoundHandler::setChannelVolume(int channel, ui32 percent)
{
	float gain = static_cast<float>(percent) / 100.f;

	// channel of -1 means "every channel", same as in SDL2_mixer
	if(channel == -1)
	{
		for(auto * track : channels)
			MIX_SetTrackGain(track, gain);
	}
	else if(getChannel(channel))
		MIX_SetTrackGain(getChannel(channel), gain);
}

void CSoundHandler::setCallback(int channel, std::function<void()> function)
{
	{
		std::lock_guard lock(mutexCallbacks);
		if(auto it = callbacks.find(channel); it != callbacks.end())
		{
			it->second.push_back(std::move(function));
			return;
		}
	}
	function();
}

void CSoundHandler::resetCallback(int channel)
{
	std::scoped_lock lockGuard(mutexCallbacks);

	callbacks.erase(channel);
}

void CSoundHandler::soundFinishedCallback(int channel)
{
	std::vector<std::function<void()>> callback;
	bool completed = false;
	{
		std::lock_guard lock(mutexCallbacks);
		if(auto chunk = playingChunks.find(channel); chunk != playingChunks.end())
		{
			std::lock_guard completionLock(completion->mutex);
			completion->chunks.push_back({std::move(chunk->second), getChannel(channel)});
			playingChunks.erase(chunk);
			completed = true;
		}
		if(auto it = callbacks.find(channel); it != callbacks.end())
		{
			callback = std::move(it->second);
			callbacks.erase(it);
		}
	}
	if(completed)
	{
		completion->reclaimer.notifyReclaimableChange();
		if(ENGINE)
			ENGINE->dispatchMainThread([weak = std::weak_ptr<CompletionState>(completion)]
			{
				if(auto state = weak.lock())
				{
					std::lock_guard lock(state->mutexCache);
					drainFinishedChunks(*state);
				}
			});
	}
	if(!callback.empty() && ENGINE)
		ENGINE->dispatchMainThread([callback = std::move(callback)]
		{
			for(const auto & entry : callback)
				entry();
		});
}

int CSoundHandler::ambientGetRange() const
{
	return ambientConfig["range"].Integer();
}

void CSoundHandler::ambientUpdateChannels(std::map<AudioPath, int> soundsArg)
{
	std::scoped_lock guard(mutex);

	std::vector<AudioPath> stoppedSounds;
	for(const auto & pair : ambientChannels)
	{
		const auto & soundId = pair.first;
		const int channel = pair.second;

		if(!vstd::contains(soundsArg, soundId))
		{
			ambientStopSound(soundId);
			stoppedSounds.push_back(soundId);
		}
		else
		{
			int channelVolume = ambientDistToVolume(soundsArg[soundId]);
			channelVolumes[channel] = channelVolume;
			updateChannelVolume(channel);
		}
	}
	for(const auto & soundId : stoppedSounds)
	{
		channelVolumes.erase(ambientChannels[soundId]);
		ambientChannels.erase(soundId);
	}

	for(const auto & pair : soundsArg)
	{
		const auto & soundId = pair.first;
		const int distance = pair.second;

		if(!vstd::contains(ambientChannels, soundId))
		{
			int channel = playSoundLooped(soundId);
			int channelVolume = ambientDistToVolume(distance);
			channelVolumes[channel] = channelVolume;

			updateChannelVolume(channel);
			ambientChannels[soundId] = channel;
		}
	}
}

void CSoundHandler::ambientStopAllChannels()
{
	std::scoped_lock guard(mutex);

	for(const auto & ch : ambientChannels)
	{
		ambientStopSound(ch.first);
	}
	channelVolumes.clear();
	ambientChannels.clear();
}

#pragma once

// Puts the voice packets of one talker in playing order. It holds no codec and no engine type, so it compiles alone for its test.

#include <string.h>

enum
{
	VOICE_JITTER_SLOTS = 16,
	VOICE_JITTER_START = 3,				// frames that wait before a talk spurt plays
	VOICE_JITTER_SKIP = 10,				// frames ahead at which playback jumps forward
	VOICE_JITTER_MAX_MISSED = 5,	// concealed frames in a row that end a talk spurt
	VOICE_JITTER_STALE_MS = 300,	// waiting frames older than this belong to a spurt that never played
	VOICE_JITTER_MAX_PAYLOAD = 400
};

struct VoiceJitterFrame
{
	bool used;
	unsigned short seq;
	int len;
	unsigned char data[VOICE_JITTER_MAX_PAYLOAD];
};

struct VoiceJitter
{
	VoiceJitterFrame frames[VOICE_JITTER_SLOTS];
	bool playing;
	unsigned short playSeq;
	int missed;
	unsigned int lastPacketMs;
};

enum VoiceJitterPlay
{
	VOICE_JITTER_NOTHING,	// the talker is silent
	VOICE_JITTER_FRAME,		// decode the frame
	VOICE_JITTER_RECOVER,	// decode the low rate copy of the lost frame that the given next frame carries
	VOICE_JITTER_CONCEAL	// the frame is lost, the codec fills the gap
};

inline void voiceJitterClear(VoiceJitter &jitter)
{
	for (int i = 0; i < VOICE_JITTER_SLOTS; ++i)
	{
		jitter.frames[i].used = false;
	}
	jitter.playing = false;
	jitter.missed = 0;
}

inline void voiceJitterStore(VoiceJitter &jitter, unsigned short seq, const unsigned char *payload, int len, unsigned int now)
{
	if (len <= 0 || len > VOICE_JITTER_MAX_PAYLOAD)
	{
		return;
	}
	if (!jitter.playing && now - jitter.lastPacketMs > VOICE_JITTER_STALE_MS)
	{
		voiceJitterClear(jitter);
	}
	jitter.lastPacketMs = now;

	if (jitter.playing)
	{
		const int ahead = (short)(seq - jitter.playSeq);
		if (ahead < 0)
		{
			return;
		}
		if (ahead >= VOICE_JITTER_SLOTS)
		{
			voiceJitterClear(jitter);
		}
		else if (ahead > VOICE_JITTER_SKIP)
		{
			// The buffer ran deep after a stall, so playback jumps to keep the delay short.
			const unsigned short target = (unsigned short)(seq - VOICE_JITTER_START);
			while (jitter.playSeq != target)
			{
				jitter.frames[jitter.playSeq % VOICE_JITTER_SLOTS].used = false;
				++jitter.playSeq;
			}
		}
	}

	VoiceJitterFrame &frame = jitter.frames[seq % VOICE_JITTER_SLOTS];
	frame.used = true;
	frame.seq = seq;
	frame.len = len;
	memcpy(frame.data, payload, len);
}

// Steps playback by one frame. 'started' is set on the first frame of a talk spurt, where the caller resets its decoder.
inline VoiceJitterPlay voiceJitterNext(VoiceJitter &jitter, const VoiceJitterFrame *&frame, bool &started)
{
	frame = 0;
	started = false;
	if (!jitter.playing)
	{
		int count = 0;
		unsigned short oldest = 0;
		for (int i = 0; i < VOICE_JITTER_SLOTS; ++i)
		{
			if (!jitter.frames[i].used)
			{
				continue;
			}
			if (count == 0 || (short)(jitter.frames[i].seq - oldest) < 0)
			{
				oldest = jitter.frames[i].seq;
			}
			++count;
		}
		if (count < VOICE_JITTER_START)
		{
			return VOICE_JITTER_NOTHING;
		}
		jitter.playing = true;
		jitter.playSeq = oldest;
		jitter.missed = 0;
		started = true;
	}

	VoiceJitterPlay play;
	VoiceJitterFrame &current = jitter.frames[jitter.playSeq % VOICE_JITTER_SLOTS];
	if (current.used && current.seq == jitter.playSeq)
	{
		current.used = false;
		jitter.missed = 0;
		frame = &current;
		play = VOICE_JITTER_FRAME;
	}
	else
	{
		if (++jitter.missed > VOICE_JITTER_MAX_MISSED)
		{
			voiceJitterClear(jitter);
			return VOICE_JITTER_NOTHING;
		}
		const unsigned short nextSeq = (unsigned short)(jitter.playSeq + 1);
		const VoiceJitterFrame &next = jitter.frames[nextSeq % VOICE_JITTER_SLOTS];
		if (next.used && next.seq == nextSeq)
		{
			frame = &next;
			play = VOICE_JITTER_RECOVER;
		}
		else
		{
			play = VOICE_JITTER_CONCEAL;
		}
	}
	++jitter.playSeq;
	return play;
}

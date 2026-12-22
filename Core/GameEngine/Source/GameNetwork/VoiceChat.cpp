#include "PreRTS.h"

#include "GameNetwork/VoiceChat.h"

#include <Utility/algorithm_adapter.h>

VoiceChat *TheVoiceChat = nullptr;

#if defined(RTS_VOICE_CHAT) && RTS_ZEROHOUR

#include <mmsystem.h>
#include <process.h>
#include <math.h>
#include <opus.h>

#include "Common/GlobalData.h"
#include "Common/MultiplayerSettings.h"
#include "Common/OptionPreferences.h"
#include "Common/PlayerTemplate.h"
#include "Common/UnicodeString.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GlobalLanguage.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Keyboard.h"
#include "GameClient/MetaEvent.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/udp.h"
#include "GameNetwork/VoiceJitter.h"
#if defined(GENONLINE)
#include "GameNetwork/GenOnline/GenOnlineForkVoice.h"
#endif

extern HWND ApplicationHWnd;

// The worker thread owns the audio devices, the codec and the LAN socket.
// The main thread owns the peer list, the talk key and every call into the online mesh.

enum
{
	SAMPLE_RATE = 16000,
	FRAME_SAMPLES = 320,		// 20 ms
	FRAME_BYTES = FRAME_SAMPLES * 2,
	BITRATE = 20000,
	CAPTURE_BUFFERS = 8,
	PLAY_BUFFERS = 8,
	PLAY_LEAD = 3,					// frames kept queued on the output device
	HEADER_BYTES = 4,
	MAX_PAYLOAD = VOICE_JITTER_MAX_PAYLOAD,
	MAX_PACKET = HEADER_BYTES + MAX_PAYLOAD,
	OUT_QUEUE = 64,
	LAN_PORT = 8089,
	PEER_REFRESH_MS = 500,
	HELLO_INTERVAL_MS = 2000,
	HELLO_TRIES = 5,
	KEY_TAIL_MS = 250,			// keeps the last syllable after the key is released
	KEY_STALE_MS = 2000,		// a stalled main thread cannot see the key come up
	OPEN_MIC_HANG_MS = 600,
	TALKING_SHOWN_MS = 300,
	SPEECH_FRAMES = 6,			// loud frames that count as speech, more than the clicks of a tapped key fill
	RETRY_MS = 5000,
	MIC_TEST_KEEP_MS = 1000,	// a menu that closed without a word cannot leave the test running
	TALKER_GAP = 6,					// pixels between the mark and the name in a talker line
	TALKER_NAME_CHARS = 7,	// a longer name is cut in a talker line
	NO_ARMY = -1000,				// no player template has this number
	MAX_MUTED = 32,
	MUTE_BUTTONS = 32,			// three menus hold one per slot
	MUTE_BUTTON_SIZE = 16,
	MIC_BOOST = 3,					// the factor of the boost option
	LEVEL_FULL = 1000,			// the microphone level at 0 dB
	LEVEL_FALL = 40,				// how far the level may drop per frame
	BUSY_WAIT_MS = 10,
	IDLE_WAIT_MS = 200
};

static const UnsignedByte PACKET_MAGIC = 0xC7;
static const UnsignedByte PACKET_HELLO = 1;	// byte 2 is 1 when the sender wants a hello back
static const UnsignedByte PACKET_AUDIO = 2;	// bytes 2 and 3 are the sequence number, low byte first
static const Real OPEN_MIC_MIN_RMS = 400.0f;
static const Real SPEECH_MIN_RMS = 200.0f;	// -44 dB, below the open microphone's gate so a quiet talker is still listed

struct VoicePeer
{
	Bool present;						///< a human in this slot other than the local player
	VoicePeerID id;
	UnicodeString name;			///< the talker line's text, a short name with the army
	Int army;								///< the player template the text was made for
	Color color;						///< the house colour, for the talker line
	Bool audience;					///< gets the local player's voice
	Bool heard;							///< may be played to the local player
	Bool shown;							///< the speaker indicator may list it
	Bool muted;
	Bool capable;						///< has answered on the voice channel
	Int hellosSent;
	UnsignedInt nextHelloMs;
	OpusDecoder *decoder;
	VoiceJitter jitter;
	Int loudFrames;					///< see hearsSpeech
	UnsignedInt lastSpeechMs;
};

struct QueuedPacket
{
	VoicePeerID id;
	Int len;
	UnsignedByte data[MAX_PACKET];
};

struct VoiceChatState
{
	// Shared, guarded by lock.
	CRITICAL_SECTION lock;
	VoicePeer peers[MAX_SLOTS];
	UnicodeString localName;
	Int localArmy;
	Color localColor;
	Int peerCount;
	Bool online;
	UnsignedInt lanIP;
	Bool keyDown;
	Bool openMic;
	UnsignedInt mainTickMs;
	UnsignedInt localSpeechMs;
	QueuedPacket outQueue[OUT_QUEUE];	///< online packets the worker made, for the main thread to send
	Int outHead;
	Int outCount;

	// Main thread only.
	UnsignedInt lastRefreshMs;
	UnsignedInt micTestMs;
	DisplayString *talkerStrings[MAX_SLOTS + 2];	///< the mark, then a line per talker
	VoicePeerID mutedIds[MAX_MUTED];
	Int mutedCount;

	// Set once before the worker starts.
	DWORD mainThreadId;
	HANDLE thread;
	HANDLE wake;
	volatile LONG quit;
	OpusDecoder *testDecoder;

	// Written by the main thread, read by the worker.
	volatile LONG receivePercent;
	volatile LONG transmitPercent;	///< the boost is multiplied in
	volatile LONG micTest;
	volatile LONG micLevel;					///< written by the worker

	// Worker thread only.
	SOCKET sock;
	UnsignedInt sockIP;
	UnsignedInt sockRetryMs;
	HWAVEIN waveIn;
	WAVEHDR captureHdr[CAPTURE_BUFFERS];
	Short captureData[CAPTURE_BUFFERS][FRAME_SAMPLES];
	Int captureNext;
	Bool capturing;
	UnsignedInt captureRetryMs;
	OpusEncoder *encoder;
	UnsignedShort sendSeq;
	UnsignedInt talkUntilMs;
	Int localLoudFrames;						///< see hearsSpeech
	Real noiseFloor;
	HWAVEOUT waveOut;
	WAVEHDR playHdr[PLAY_BUFFERS];
	Short playData[PLAY_BUFFERS][FRAME_SAMPLES];
	UnsignedInt playRetryMs;
};

struct VoiceLock
{
	VoiceLock(VoiceChatState &s) : m_lock(s.lock)
	{
		EnterCriticalSection(&m_lock);
	}
	~VoiceLock()
	{
		LeaveCriticalSection(&m_lock);
	}
	CRITICAL_SECTION &m_lock;
};

static void fillWaveFormat(WAVEFORMATEX &format)
{
	memset(&format, 0, sizeof(format));
	format.wFormatTag = WAVE_FORMAT_PCM;
	format.nChannels = 1;
	format.nSamplesPerSec = SAMPLE_RATE;
	format.wBitsPerSample = 16;
	format.nBlockAlign = 2;
	format.nAvgBytesPerSec = SAMPLE_RATE * 2;
}

// Main thread only, because it frees the name.
static void resetPeer(VoicePeer &peer)
{
	if (peer.decoder != nullptr)
	{
		opus_decoder_destroy(peer.decoder);
		peer.decoder = nullptr;
	}
	voiceJitterClear(peer.jitter);
	peer.present = FALSE;
	peer.id = 0;
	peer.name.clear();
	peer.army = NO_ARMY;
	peer.color = 0;
	peer.audience = FALSE;
	peer.heard = FALSE;
	peer.shown = FALSE;
	peer.muted = FALSE;
	peer.capable = FALSE;
	peer.hellosSent = 0;
	peer.nextHelloMs = 0;
	peer.jitter.playSeq = 0;
	peer.jitter.lastPacketMs = 0;
	peer.loudFrames = 0;
	peer.lastSpeechMs = 0;
}

static Bool isObserverSlot(const GameSlot *slot)
{
	return slot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER;
}

// Observers hear each other. Players hear the other players of their team.
static Bool sharesTeamVoice(const GameSlot *local, const GameSlot *other)
{
	if (isObserverSlot(local) || isObserverSlot(other))
	{
		return isObserverSlot(local) && isObserverSlot(other);
	}
	return local->getTeamNumber() >= 0 && local->getTeamNumber() == other->getTeamNumber();
}

// Call with the lock held. LAN packets leave from the worker only.
static Bool sendToPeer(VoiceChatState &s, const VoicePeer &peer, const UnsignedByte *data, Int len)
{
	if (s.online)
	{
#if defined(GENONLINE)
		if (GetCurrentThreadId() == s.mainThreadId)
		{
			return GenOnlineForkVoiceSend(peer.id, data, len);
		}
		if (s.outCount == OUT_QUEUE)
		{
			s.outHead = (s.outHead + 1) % OUT_QUEUE;
			--s.outCount;
		}
		QueuedPacket &queued = s.outQueue[(s.outHead + s.outCount) % OUT_QUEUE];
		queued.id = peer.id;
		queued.len = len;
		memcpy(queued.data, data, len);
		++s.outCount;
		return TRUE;
#else
		return FALSE;
#endif
	}
	if (s.sock == INVALID_SOCKET)
	{
		return FALSE;
	}
	sockaddr_in to;
	memset(&to, 0, sizeof(to));
	to.sin_family = AF_INET;
	to.sin_port = htons(LAN_PORT);
	to.sin_addr.s_addr = htonl((UnsignedInt)peer.id);
	return sendto(s.sock, (const char *)data, len, 0, (const sockaddr *)&to, sizeof(to)) > 0;
}

static Bool sendHello(VoiceChatState &s, const VoicePeer &peer, Bool wantsAnswer)
{
	const UnsignedByte packet[HEADER_BYTES] = { PACKET_MAGIC, PACKET_HELLO, (UnsignedByte)(wantsAnswer ? 1 : 0), 0 };
	return sendToPeer(s, peer, packet, sizeof(packet));
}

// Call with the lock held, on the thread that owns the transport.
static void sendHellos(VoiceChatState &s, UnsignedInt now)
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		VoicePeer &peer = s.peers[i];
		if (!peer.present || peer.capable || peer.hellosSent >= HELLO_TRIES || now < peer.nextHelloMs)
		{
			continue;
		}
		peer.nextHelloMs = now + HELLO_INTERVAL_MS;
		if (sendHello(s, peer, TRUE))
		{
			++peer.hellosSent;
		}
	}
}

static Bool hasListener(const VoiceChatState &s)
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (s.peers[i].present && s.peers[i].capable && s.peers[i].audience)
		{
			return TRUE;
		}
	}
	return FALSE;
}

// The keyboard device knows no mouse button, so Windows is asked while the game has the focus.
static Bool isBoundKeyDown(Int key)
{
	Int button = 0;
	switch (key)
	{
		case MK_MOUSE3:
			button = VK_MBUTTON;
			break;
		case MK_MOUSE4:
			button = VK_XBUTTON1;
			break;
		case MK_MOUSE5:
			button = VK_XBUTTON2;
			break;
		default:
			return TheKeyboard->isKeyDown((KeyDefType)key);
	}
	return GetForegroundWindow() == ApplicationHWnd && (GetAsyncKeyState(button) & 0x8000) != 0;
}

static Bool isTypingText()
{
	GameWindow *focus = TheWindowManager != nullptr ? TheWindowManager->winGetFocus() : nullptr;
	return (focus != nullptr && BitIsSet(focus->winGetStyle(), GWS_ENTRY_FIELD)) || IsInGameChatActive();
}

// The key of the VOICE_TALK command. Its modifiers must be held, and other modifiers do not block it.
static Bool isTalkKeyDown()
{
	// A talk key pressed while it writes a letter stays with the text field until it is released.
	static Bool heldForText = FALSE;

	if (TheMetaMap == nullptr || TheKeyboard == nullptr)
	{
		return FALSE;
	}
	const Bool typing = isTypingText();
	Bool anyTyped = FALSE;
	for (const MetaMapRec *rec = TheMetaMap->getFirstMetaMapRec(); rec != nullptr; rec = rec->m_next)
	{
		if (rec->m_meta != GameMessage::MSG_META_VOICE_TALK || rec->m_key == MK_NONE)
		{
			continue;
		}
		if (!isBoundKeyDown(rec->m_key))
		{
			continue;
		}
		if ((rec->m_modState & CTRL) != 0 && !TheKeyboard->isCtrl())
		{
			continue;
		}
		if ((rec->m_modState & ALT) != 0 && !TheKeyboard->isAlt())
		{
			continue;
		}
		if ((rec->m_modState & SHIFT) != 0 && !TheKeyboard->isShift())
		{
			continue;
		}
		const Bool writesLetter = (rec->m_modState & (CTRL | ALT)) == 0 && TheKeyboard->getPrintableKey((KeyDefType)rec->m_key, 0) != L'\0';
		if (!writesLetter)
		{
			return TRUE;
		}
		anyTyped = TRUE;
		if (typing)
		{
			heldForText = TRUE;
		}
	}
	if (!anyTyped)
	{
		heldForText = FALSE;
	}
	return anyTyped && !heldForText;
}

// Call with the lock held.
static void storeFrame(VoicePeer &peer, UnsignedShort seq, const UnsignedByte *payload, Int len, UnsignedInt now)
{
	if (peer.decoder == nullptr)
	{
		Int error = 0;
		peer.decoder = opus_decoder_create(SAMPLE_RATE, 1, &error);
		if (peer.decoder == nullptr)
		{
			return;
		}
	}
	voiceJitterStore(peer.jitter, seq, payload, len, now);
}

static void handlePacket(VoiceChatState &s, VoicePeerID sender, const UnsignedByte *data, Int len)
{
	if (data == nullptr || len < HEADER_BYTES || len > MAX_PACKET || data[0] != PACKET_MAGIC)
	{
		return;
	}

	VoiceLock lock(s);
	VoicePeer *peer = nullptr;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (s.peers[i].present && s.peers[i].id == sender)
		{
			peer = &s.peers[i];
			break;
		}
	}
	if (peer == nullptr)
	{
		return;
	}

	peer->capable = TRUE;
	if (data[1] == PACKET_HELLO)
	{
		if (data[2] != 0)
		{
			sendHello(s, *peer, FALSE);
		}
		return;
	}
	if (data[1] != PACKET_AUDIO || len == HEADER_BYTES || !peer->heard || peer->muted)
	{
		return;
	}
	const UnsignedShort seq = (UnsignedShort)(data[2] | (data[3] << 8));
	storeFrame(*peer, seq, data + HEADER_BYTES, len - HEADER_BYTES, timeGetTime());
}

static Real frameRms(const Short *pcm)
{
	Real sum = 0.0f;
	for (Int i = 0; i < FRAME_SAMPLES; ++i)
	{
		sum += (Real)pcm[i] * (Real)pcm[i];
	}
	return sqrtf(sum / (Real)FRAME_SAMPLES);
}

// Once TRUE it stays TRUE until the caller zeroes loudFrames for the next transmission, so pauses between words do not count.
static Bool hearsSpeech(Int &loudFrames, Real rms)
{
	if (loudFrames < SPEECH_FRAMES)
	{
		loudFrames = rms >= SPEECH_MIN_RMS ? loudFrames + 1 : max(0, loudFrames - 1);
	}
	return loudFrames >= SPEECH_FRAMES;
}

// Decodes the peer's next 20 ms. FALSE while the peer is silent. Call with the lock held.
static Bool nextPeerFrame(VoicePeer &peer, Short *pcm, UnsignedInt now)
{
	if (peer.decoder == nullptr)
	{
		return FALSE;
	}
	const VoiceJitterFrame *frame = nullptr;
	bool started = false;
	const VoiceJitterPlay play = voiceJitterNext(peer.jitter, frame, started);
	if (started)
	{
		opus_decoder_ctl(peer.decoder, OPUS_RESET_STATE);
		// A gap in the packets starts a new spurt too, and a name that still shows must not blink off.
		if (now - peer.lastSpeechMs >= TALKING_SHOWN_MS)
		{
			peer.loudFrames = 0;
		}
	}

	Int samples = 0;
	if (play == VOICE_JITTER_FRAME)
	{
		samples = opus_decode(peer.decoder, frame->data, frame->len, pcm, FRAME_SAMPLES, 0);
		if (samples == FRAME_SAMPLES && hearsSpeech(peer.loudFrames, frameRms(pcm)))
		{
			peer.lastSpeechMs = now;
		}
	}
	else if (play == VOICE_JITTER_RECOVER)
	{
		samples = opus_decode(peer.decoder, frame->data, frame->len, pcm, FRAME_SAMPLES, 1);
	}
	else if (play == VOICE_JITTER_CONCEAL)
	{
		samples = opus_decode(peer.decoder, nullptr, 0, pcm, FRAME_SAMPLES, 0);
	}
	return samples == FRAME_SAMPLES;
}

//-------------------------------------------------------------------------------------------------
// Worker thread
//-------------------------------------------------------------------------------------------------

static void closeSocket(VoiceChatState &s)
{
	if (s.sock != INVALID_SOCKET)
	{
		VoiceLock lock(s);
		closesocket(s.sock);
		s.sock = INVALID_SOCKET;
	}
}

static void openSocket(VoiceChatState &s, UnsignedInt lanIP, UnsignedInt now)
{
	if (s.sock != INVALID_SOCKET && s.sockIP != lanIP)
	{
		closeSocket(s);
	}
	if (s.sock != INVALID_SOCKET || lanIP == 0 || now < s.sockRetryMs)
	{
		return;
	}

	const SOCKET sock = socket(AF_INET, SOCK_DGRAM, 0);
	if (sock == INVALID_SOCKET)
	{
		s.sockRetryMs = now + RETRY_MS;
		return;
	}
	sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons(LAN_PORT);
	addr.sin_addr.s_addr = htonl(lanIP);
	u_long nonBlocking = 1;
	if (bind(sock, (const sockaddr *)&addr, sizeof(addr)) != 0 || ioctlsocket(sock, FIONBIO, &nonBlocking) != 0)
	{
		closesocket(sock);
		s.sockRetryMs = now + RETRY_MS;
		return;
	}

	VoiceLock lock(s);
	s.sock = sock;
	s.sockIP = lanIP;
}

static void receiveLan(VoiceChatState &s)
{
	if (s.sock == INVALID_SOCKET)
	{
		return;
	}
	UnsignedByte buffer[MAX_PACKET];
	for (Int i = 0; i < 64; ++i)
	{
		sockaddr_in from;
		int fromLen = sizeof(from);
		const Int len = recvfrom(s.sock, (char *)buffer, sizeof(buffer), 0, (sockaddr *)&from, &fromLen);
		if (len > 0)
		{
			handlePacket(s, (VoicePeerID)ntohl(from.sin_addr.s_addr), buffer, len);
		}
		else if (len == 0 || WSAGetLastError() == WSAEWOULDBLOCK)
		{
			break;
		}
	}
}

static void stopCapture(VoiceChatState &s)
{
	if (s.capturing)
	{
		waveInReset(s.waveIn);
		s.capturing = FALSE;
	}
}

static void closeCapture(VoiceChatState &s)
{
	stopCapture(s);
	if (s.waveIn != nullptr)
	{
		for (Int i = 0; i < CAPTURE_BUFFERS; ++i)
		{
			waveInUnprepareHeader(s.waveIn, &s.captureHdr[i], sizeof(WAVEHDR));
		}
		waveInClose(s.waveIn);
		s.waveIn = nullptr;
	}
}

static void startCapture(VoiceChatState &s, UnsignedInt now)
{
	if (s.encoder == nullptr || now < s.captureRetryMs)
	{
		return;
	}
	if (s.waveIn == nullptr)
	{
		WAVEFORMATEX format;
		fillWaveFormat(format);
		if (waveInOpen(&s.waveIn, WAVE_MAPPER, &format, (DWORD_PTR)s.wake, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR)
		{
			s.waveIn = nullptr;
			s.captureRetryMs = now + RETRY_MS;
			return;
		}
		for (Int i = 0; i < CAPTURE_BUFFERS; ++i)
		{
			memset(&s.captureHdr[i], 0, sizeof(WAVEHDR));
			s.captureHdr[i].lpData = (LPSTR)s.captureData[i];
			s.captureHdr[i].dwBufferLength = FRAME_BYTES;
			waveInPrepareHeader(s.waveIn, &s.captureHdr[i], sizeof(WAVEHDR));
		}
	}
	for (Int i = 0; i < CAPTURE_BUFFERS; ++i)
	{
		waveInAddBuffer(s.waveIn, &s.captureHdr[i], sizeof(WAVEHDR));
	}
	s.captureNext = 0;
	s.localLoudFrames = 0;
	opus_encoder_ctl(s.encoder, OPUS_RESET_STATE);
	if (waveInStart(s.waveIn) != MMSYSERR_NOERROR)
	{
		waveInReset(s.waveIn);
		s.captureRetryMs = now + RETRY_MS;
		return;
	}
	s.capturing = TRUE;
}

// A null frame writes silence.
static void writePlayFrame(VoiceChatState &s, const Short *pcm);
static Bool openPlayback(VoiceChatState &s, UnsignedInt now);
static Int countQueuedPlayBuffers(const VoiceChatState &s);

// Plays the frame as a listener would get it, through the codec.
static void playTestFrame(VoiceChatState &s, const UnsignedByte *payload, Int len, UnsignedInt now)
{
	Short pcm[FRAME_SAMPLES];
	if (s.testDecoder == nullptr || opus_decode(s.testDecoder, payload, len, pcm, FRAME_SAMPLES, 0) != FRAME_SAMPLES)
	{
		return;
	}
	if (!openPlayback(s, now))
	{
		return;
	}
	if (countQueuedPlayBuffers(s) == 0)
	{
		for (Int i = 0; i < PLAY_LEAD - 1; ++i)
		{
			writePlayFrame(s, nullptr);
		}
	}
	const Int volume = s.receivePercent;
	for (Int k = 0; k < FRAME_SAMPLES; ++k)
	{
		pcm[k] = (Short)std::clamp(pcm[k] * volume / 100, -32768, 32767);
	}
	writePlayFrame(s, pcm);
}

static void sendCapturedFrame(VoiceChatState &s, Short *pcm, Bool openMic, Bool test, UnsignedInt now)
{
	const Int gain = s.transmitPercent;
	for (Int i = 0; i < FRAME_SAMPLES; ++i)
	{
		if (gain != 100)
		{
			pcm[i] = (Short)std::clamp(pcm[i] * gain / 100, -32768, 32767);
		}
	}
	const Real rms = frameRms(pcm);

	// The meter covers the 60 dB below full scale and falls slowly, so short peaks stay readable.
	const Real decibels = rms > 1.0f ? 20.0f * log10f(rms / 32768.0f) : -100.0f;
	const Int level = (Int)(std::clamp((decibels + 60.0f) / 60.0f, 0.0f, 1.0f) * (Real)LEVEL_FULL);
	InterlockedExchange(&s.micLevel, max(level, (Int)s.micLevel - LEVEL_FALL));

	if (test)
	{
		UnsignedByte payload[MAX_PAYLOAD];
		const Int bytes = opus_encode(s.encoder, pcm, FRAME_SAMPLES, payload, MAX_PAYLOAD);
		if (bytes > 0)
		{
			playTestFrame(s, payload, bytes, now);
		}
		return;
	}

	if (openMic)
	{
		if (rms > max(OPEN_MIC_MIN_RMS, s.noiseFloor * 3.0f))
		{
			s.talkUntilMs = now + OPEN_MIC_HANG_MS;
			// A steady noise above the gate raises the floor until the gate closes again.
			s.noiseFloor += (rms - s.noiseFloor) * 0.0005f;
		}
		else
		{
			s.noiseFloor += (rms - s.noiseFloor) * 0.05f;
		}
		if (now >= s.talkUntilMs)
		{
			s.localLoudFrames = 0;
			return;
		}
	}

	UnsignedByte packet[MAX_PACKET];
	const Int bytes = opus_encode(s.encoder, pcm, FRAME_SAMPLES, packet + HEADER_BYTES, MAX_PAYLOAD);
	if (bytes <= 0)
	{
		return;
	}
	packet[0] = PACKET_MAGIC;
	packet[1] = PACKET_AUDIO;
	packet[2] = (UnsignedByte)(s.sendSeq & 0xFF);
	packet[3] = (UnsignedByte)(s.sendSeq >> 8);
	++s.sendSeq;

	VoiceLock lock(s);
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const VoicePeer &peer = s.peers[i];
		if (peer.present && peer.capable && peer.audience)
		{
			sendToPeer(s, peer, packet, HEADER_BYTES + bytes);
		}
	}
	if (hearsSpeech(s.localLoudFrames, rms))
	{
		s.localSpeechMs = now;
	}
}

static void updateCapture(VoiceChatState &s, Bool run, Bool openMic, Bool test, UnsignedInt now)
{
	if (run && !s.capturing)
	{
		startCapture(s, now);
	}
	else if (!run && s.capturing)
	{
		stopCapture(s);
	}
	if (!s.capturing)
	{
		InterlockedExchange(&s.micLevel, 0);
		return;
	}

	for (Int i = 0; i < CAPTURE_BUFFERS; ++i)
	{
		WAVEHDR &hdr = s.captureHdr[s.captureNext];
		if ((hdr.dwFlags & WHDR_DONE) == 0)
		{
			break;
		}
		if (hdr.dwBytesRecorded == FRAME_BYTES)
		{
			sendCapturedFrame(s, (Short *)hdr.lpData, openMic, test, now);
		}
		waveInAddBuffer(s.waveIn, &hdr, sizeof(WAVEHDR));
		s.captureNext = (s.captureNext + 1) % CAPTURE_BUFFERS;
	}
}

static void closePlayback(VoiceChatState &s)
{
	if (s.waveOut != nullptr)
	{
		waveOutReset(s.waveOut);
		for (Int i = 0; i < PLAY_BUFFERS; ++i)
		{
			waveOutUnprepareHeader(s.waveOut, &s.playHdr[i], sizeof(WAVEHDR));
		}
		waveOutClose(s.waveOut);
		s.waveOut = nullptr;
	}
}

static Bool openPlayback(VoiceChatState &s, UnsignedInt now)
{
	if (s.waveOut != nullptr)
	{
		return TRUE;
	}
	if (now < s.playRetryMs)
	{
		return FALSE;
	}
	WAVEFORMATEX format;
	fillWaveFormat(format);
	if (waveOutOpen(&s.waveOut, WAVE_MAPPER, &format, (DWORD_PTR)s.wake, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR)
	{
		s.waveOut = nullptr;
		s.playRetryMs = now + RETRY_MS;
		return FALSE;
	}
	for (Int i = 0; i < PLAY_BUFFERS; ++i)
	{
		memset(&s.playHdr[i], 0, sizeof(WAVEHDR));
		s.playHdr[i].lpData = (LPSTR)s.playData[i];
		s.playHdr[i].dwBufferLength = FRAME_BYTES;
		waveOutPrepareHeader(s.waveOut, &s.playHdr[i], sizeof(WAVEHDR));
	}
	return TRUE;
}

static Int countQueuedPlayBuffers(const VoiceChatState &s)
{
	Int queued = 0;
	for (Int i = 0; i < PLAY_BUFFERS; ++i)
	{
		if ((s.playHdr[i].dwFlags & WHDR_INQUEUE) != 0)
		{
			++queued;
		}
	}
	return queued;
}

static void writePlayFrame(VoiceChatState &s, const Short *pcm)
{
	for (Int i = 0; i < PLAY_BUFFERS; ++i)
	{
		WAVEHDR &hdr = s.playHdr[i];
		if ((hdr.dwFlags & WHDR_INQUEUE) != 0)
		{
			continue;
		}
		if (pcm != nullptr)
		{
			memcpy(hdr.lpData, pcm, FRAME_BYTES);
		}
		else
		{
			memset(hdr.lpData, 0, FRAME_BYTES);
		}
		waveOutWrite(s.waveOut, &hdr, sizeof(WAVEHDR));
		return;
	}
}

static void updatePlayback(VoiceChatState &s, UnsignedInt now)
{
	Int queued = s.waveOut != nullptr ? countQueuedPlayBuffers(s) : 0;
	while (queued < PLAY_LEAD)
	{
		Int mix[FRAME_SAMPLES] = { 0 };
		Bool heard = FALSE;
		{
			VoiceLock lock(s);
			for (Int i = 0; i < MAX_SLOTS; ++i)
			{
				Short pcm[FRAME_SAMPLES];
				if (s.peers[i].present && nextPeerFrame(s.peers[i], pcm, now))
				{
					for (Int k = 0; k < FRAME_SAMPLES; ++k)
					{
						mix[k] += pcm[k];
					}
					heard = TRUE;
				}
			}
		}
		if (!heard || !openPlayback(s, now))
		{
			break;
		}

		// An idle device first gets silence, so the frames that follow have a lead on the device clock.
		if (queued == 0)
		{
			for (; queued < PLAY_LEAD - 1; ++queued)
			{
				writePlayFrame(s, nullptr);
			}
		}

		Short out[FRAME_SAMPLES];
		const Int volume = s.receivePercent;
		for (Int k = 0; k < FRAME_SAMPLES; ++k)
		{
			out[k] = (Short)std::clamp(mix[k] * volume / 100, -32768, 32767);
		}
		writePlayFrame(s, out);
		++queued;
	}
}

// FALSE when no peer is left and the thread may sleep longer.
static Bool workerTick(VoiceChatState &s, UnsignedInt now)
{
	Bool listener;
	Bool openMic;
	Bool keyDown;
	Bool online;
	Int peerCount;
	UnsignedInt lanIP;
	{
		VoiceLock lock(s);
		listener = hasListener(s);
		openMic = s.openMic;
		keyDown = s.keyDown && now - s.mainTickMs < KEY_STALE_MS;
		online = s.online;
		peerCount = s.peerCount;
		lanIP = s.lanIP;
	}

	const Bool test = s.micTest != 0;
	if (peerCount == 0 && !test)
	{
		closeCapture(s);
		closePlayback(s);
		closeSocket(s);
		return FALSE;
	}

	if (online || peerCount == 0)
	{
		closeSocket(s);
	}
	else
	{
		openSocket(s, lanIP, now);
		receiveLan(s);
		VoiceLock lock(s);
		sendHellos(s, now);
	}

	if (keyDown)
	{
		s.talkUntilMs = now + KEY_TAIL_MS;
	}
	updateCapture(s, test || (listener && (openMic || now < s.talkUntilMs)), openMic, test, now);
	// The test owns the output device, so the other players stay silent while it runs.
	if (!test)
	{
		updatePlayback(s, now);
	}
	return TRUE;
}

static unsigned __stdcall voiceThread(void *param)
{
	VoiceChatState &s = *(VoiceChatState *)param;
	DWORD wait = IDLE_WAIT_MS;
	while (s.quit == 0)
	{
		WaitForSingleObject(s.wake, wait);
		wait = workerTick(s, timeGetTime()) ? BUSY_WAIT_MS : IDLE_WAIT_MS;
	}
	closeCapture(s);
	closePlayback(s);
	closeSocket(s);
	return 0;
}

//-------------------------------------------------------------------------------------------------
// Main thread
//-------------------------------------------------------------------------------------------------

// A slot with no colour picked yet shows as the random colour, or white.
static Color slotColor(const GameSlot *slot, Bool inMatch)
{
	// An observer's apparent colour is a finished colour, where every other slot gives an index.
	Int index = inMatch ? slot->getApparentColor() : slot->getColor();
	if (isObserverSlot(slot))
	{
		index = PLAYERTEMPLATE_OBSERVER;
	}
	const MultiplayerColorDefinition *def = TheMultiplayerSettings != nullptr ? TheMultiplayerSettings->getColor(index) : nullptr;
	return def != nullptr ? def->getColor() : GameMakeColor(255, 255, 255, 255);
}

// GameSlot's apparent getters read TheGameInfo, which is set only in a match.
static UnicodeString lobbyArmyName(Int playerTemplate)
{
	if (playerTemplate == PLAYERTEMPLATE_OBSERVER)
	{
		return TheGameText->fetch("GUI:Observer");
	}
	if (playerTemplate < 0)
	{
		return GetRandomPlayerTemplateDisplayName(playerTemplate);
	}
	const PlayerTemplate *found = ThePlayerTemplateStore->getNthPlayerTemplate(playerTemplate);
	return found != nullptr ? found->getDisplayName() : UnicodeString::TheEmptyString;
}

// Remade only when the army changes, because the army's name is logged on every fetch.
static void refreshTalkerText(const GameSlot *slot, UnicodeString &text, Int &army, Bool inMatch)
{
	const Int shown = inMatch ? slot->getApparentPlayerTemplate() : slot->getPlayerTemplate();
	if (army == shown)
	{
		return;
	}
	army = shown;
	text = slot->getName();
	text.truncateTo(TALKER_NAME_CHARS);
	const UnicodeString armyName = inMatch ? slot->getApparentPlayerTemplateDisplayName() : lobbyArmyName(shown);
	if (!armyName.isEmpty())
	{
		text.concat(L" (");
		text.concat(armyName);
		text.concat(L")");
	}
}

static Int findMuted(const VoiceChatState &s, VoicePeerID id)
{
	for (Int i = 0; i < s.mutedCount; ++i)
	{
		if (s.mutedIds[i] == id)
		{
			return i;
		}
	}
	return -1;
}

// Call with the lock held.
static void refreshPeers(VoiceChatState &s, UnsignedInt now)
{
	GameInfo *game = nullptr;
	Bool online = FALSE;
	if (TheGlobalData->m_voiceChat)
	{
#if defined(GENONLINE)
		game = GenOnlineForkVoiceGame();
		online = game != nullptr;
#endif
		if (game == nullptr && TheLAN != nullptr)
		{
			game = TheLAN->GetMyGame();
		}
	}
	const Int localSlot = (game != nullptr && game->isInGame()) ? game->getLocalSlotNum() : -1;
	if (localSlot < 0)
	{
		game = nullptr;
	}
	if (online != s.online)
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			resetPeer(s.peers[i]);
		}
		s.online = online;
		s.outCount = 0;
	}
	s.lanIP = (!online && TheLAN != nullptr) ? TheLAN->GetLocalIP() : 0;

	const Bool inMatch = game != nullptr && game->isGameInProgress();
	const GameSlot *local = game != nullptr ? game->getConstSlot(localSlot) : nullptr;
	const Bool apparent = game != nullptr && TheGameInfo == game;
	if (local != nullptr)
	{
		refreshTalkerText(local, s.localName, s.localArmy, apparent);
		s.localColor = slotColor(local, apparent);
	}
	else
	{
		s.localArmy = NO_ARMY;
	}
	// A player may talk to the whole match. An observer sees every base, so observers reach only each other.
	const Bool toAll = local != nullptr && TheGlobalData->m_voiceTalkAll && !isObserverSlot(local);
	// An observer has no enemies, and a player without a team has no allies for the default to list.
	const Int indicator = TheGlobalData->m_voiceIndicatorMode;
	const Bool showAll = !inMatch || isObserverSlot(local) || indicator == VoiceIndicatorMode_All
		|| (indicator == VoiceIndicatorMode_TalkMode && (toAll || local->getTeamNumber() < 0));
	s.peerCount = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		VoicePeer &peer = s.peers[i];
		const GameSlot *slot = (game != nullptr && i != localSlot) ? game->getConstSlot(i) : nullptr;
		VoicePeerID id = 0;
		if (slot != nullptr && slot->isHuman() && !slot->disconnected())
		{
#if defined(GENONLINE)
			id = online ? GenOnlineForkVoiceUserOfSlot(game, i) : (VoicePeerID)slot->getIP();
#else
			id = (VoicePeerID)slot->getIP();
#endif
			// Two copies of the game on one PC share an address, and only one of them gets the port.
			if (!online && id == (VoicePeerID)s.lanIP)
			{
				id = 0;
			}
		}
		if (id <= 0)
		{
			if (peer.present)
			{
				resetPeer(peer);
			}
			continue;
		}
		if (!peer.present || peer.id != id)
		{
			resetPeer(peer);
			peer.present = TRUE;
			peer.id = id;
			peer.nextHelloMs = now;
			peer.muted = findMuted(s, id) >= 0;
		}
		refreshTalkerText(slot, peer.name, peer.army, apparent);
		peer.color = slotColor(slot, apparent);
		peer.audience = !inMatch || toAll || sharesTeamVoice(local, slot);
		peer.heard = !inMatch || isObserverSlot(local) || !isObserverSlot(slot);
		peer.shown = showAll || sharesTeamVoice(local, slot);
		++s.peerCount;
	}
}

VoiceChat::VoiceChat()
{
	m_state = NEW VoiceChatState;
	VoiceChatState &s = *m_state;
	InitializeCriticalSection(&s.lock);
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		s.peers[i].decoder = nullptr;
		resetPeer(s.peers[i]);
	}
	s.peerCount = 0;
	s.online = FALSE;
	s.lanIP = 0;
	s.keyDown = FALSE;
	s.openMic = FALSE;
	s.mainTickMs = 0;
	s.localSpeechMs = 0;
	s.outHead = 0;
	s.outCount = 0;
	s.lastRefreshMs = 0;
	for (Int i = 0; i < ARRAY_SIZE(s.talkerStrings); ++i)
	{
		s.talkerStrings[i] = nullptr;
	}
	s.localArmy = NO_ARMY;
	s.localColor = 0;
	s.mutedCount = 0;
	s.mainThreadId = GetCurrentThreadId();
	s.quit = 0;
	s.sock = INVALID_SOCKET;
	s.sockIP = 0;
	s.sockRetryMs = 0;
	s.waveIn = nullptr;
	s.captureNext = 0;
	s.capturing = FALSE;
	s.captureRetryMs = 0;
	s.sendSeq = 0;
	s.talkUntilMs = 0;
	s.localLoudFrames = 0;
	s.noiseFloor = 0.0f;
	s.waveOut = nullptr;
	s.playRetryMs = 0;

	s.micTest = 0;
	s.micLevel = 0;
	reloadLevels();

	Int error = 0;
	s.testDecoder = opus_decoder_create(SAMPLE_RATE, 1, &error);
	s.encoder = opus_encoder_create(SAMPLE_RATE, 1, OPUS_APPLICATION_VOIP, &error);
	if (s.encoder != nullptr)
	{
		opus_encoder_ctl(s.encoder, OPUS_SET_BITRATE(BITRATE));
		opus_encoder_ctl(s.encoder, OPUS_SET_COMPLEXITY(5));
		opus_encoder_ctl(s.encoder, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
		opus_encoder_ctl(s.encoder, OPUS_SET_INBAND_FEC(1));
		opus_encoder_ctl(s.encoder, OPUS_SET_PACKET_LOSS_PERC(10));
	}

	s.wake = CreateEvent(nullptr, FALSE, FALSE, nullptr);
	s.thread = (HANDLE)_beginthreadex(nullptr, 0, voiceThread, &s, 0, nullptr);
}

VoiceChat::~VoiceChat()
{
	VoiceChatState &s = *m_state;
	if (s.thread != nullptr)
	{
		InterlockedExchange(&s.quit, 1);
		SetEvent(s.wake);
		WaitForSingleObject(s.thread, INFINITE);
		CloseHandle(s.thread);
	}
	CloseHandle(s.wake);

	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		resetPeer(s.peers[i]);
	}
	if (s.encoder != nullptr)
	{
		opus_encoder_destroy(s.encoder);
	}
	if (s.testDecoder != nullptr)
	{
		opus_decoder_destroy(s.testDecoder);
	}
	for (Int i = 0; i < ARRAY_SIZE(s.talkerStrings); ++i)
	{
		if (s.talkerStrings[i] != nullptr && TheDisplayStringManager != nullptr)
		{
			TheDisplayStringManager->freeDisplayString(s.talkerStrings[i]);
		}
	}
	DeleteCriticalSection(&s.lock);
	delete m_state;
}

//-------------------------------------------------------------------------------------------------
// Mute buttons
//-------------------------------------------------------------------------------------------------

struct MuteButton
{
	GameWindow *window;
	GameWindow *nameField;
	Int slot;
};

static MuteButton theMuteButtons[MUTE_BUTTONS];

static MuteButton *findMuteButton(const GameWindow *window)
{
	for (Int i = 0; i < MUTE_BUTTONS; ++i)
	{
		if (theMuteButtons[i].window == window)
		{
			return &theMuteButtons[i];
		}
	}
	return nullptr;
}

static WindowMsgHandledType muteButtonSystem(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	MuteButton *button = findMuteButton(window);
	if (msg == GWM_DESTROY && button != nullptr)
	{
		button->window = nullptr;
		button->nameField = nullptr;
	}
	return MSG_IGNORED;
}

static WindowMsgHandledType muteButtonInput(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	if (msg == GWM_LEFT_DOWN)
	{
		return MSG_HANDLED;
	}
	const MuteButton *button = findMuteButton(window);
	if (msg != GWM_LEFT_UP || button == nullptr || TheVoiceChat == nullptr)
	{
		return MSG_IGNORED;
	}
	TheVoiceChat->setPeerMuted(button->slot, TheVoiceChat->getPeerState(button->slot) != VOICE_PEER_MUTED);
	return MSG_HANDLED;
}

// The icon is laid out on a 16 by 16 grid.
static void fillIconRect(Int x, Int y, Int size, Int left, Int top, Int width, Int height, Color color)
{
	// Each edge is scaled on its own, so parts that touch on the grid touch at every size.
	const Int x0 = left * size / 16;
	const Int y0 = top * size / 16;
	const Int x1 = max(x0 + 1, (left + width) * size / 16);
	const Int y1 = max(y0 + 1, (top + height) * size / 16);
	TheDisplay->drawFillRect(x + x0, y + y0, x1 - x0, y1 - y0, color);
}

static void drawMuteButton(GameWindow *window, WinInstanceData *instData)
{
	const MuteButton *button = findMuteButton(window);
	if (button == nullptr || TheVoiceChat == nullptr)
	{
		return;
	}
	const VoicePeerState state = TheVoiceChat->getPeerState(button->slot);
	if (state == VOICE_PEER_NONE)
	{
		return;
	}

	Int x, y, size, height;
	window->winGetScreenPosition(&x, &y);
	window->winGetSize(&size, &height);
	Color color = GameMakeColor(205, 205, 205, 255);
	if (state == VOICE_PEER_TALKING)
	{
		color = GameMakeColor(90, 235, 110, 255);
	}
	else if (state == VOICE_PEER_MUTED)
	{
		color = GameMakeColor(115, 115, 115, 255);
	}

	fillIconRect(x, y, size, 6, 2, 4, 7, color);		// capsule
	fillIconRect(x, y, size, 4, 7, 1, 4, color);		// cradle
	fillIconRect(x, y, size, 11, 7, 1, 4, color);
	fillIconRect(x, y, size, 4, 11, 8, 1, color);
	fillIconRect(x, y, size, 7, 12, 2, 2, color);		// stem
	fillIconRect(x, y, size, 5, 14, 6, 1, color);		// foot
	if (state == VOICE_PEER_MUTED)
	{
		const Int inset = max(2, size / 8);
		TheDisplay->drawLine(x + inset, y + inset, x + size - inset, y + height - inset, (Real)inset, GameMakeColor(235, 60, 50, 255));
	}
}

// A name box that opens its list rises above its siblings, so each shown button is put back over its own name field.
static void updateMuteButtons()
{
	for (Int i = 0; i < MUTE_BUTTONS; ++i)
	{
		const MuteButton &button = theMuteButtons[i];
		if (button.window == nullptr || BitIsSet(button.window->winGetStatus(), WIN_STATUS_DESTROYED))
		{
			continue;
		}
		const Bool hide = TheVoiceChat == nullptr || TheVoiceChat->getPeerState(button.slot) == VOICE_PEER_NONE;
		if (hide != button.window->winIsHidden())
		{
			button.window->winHide(hide);
		}
		if (hide)
		{
			continue;
		}
		GameWindow *below = button.window->winGetNext();
		while (below != nullptr && below != button.nameField)
		{
			below = below->winGetNext();
		}
		if (below == nullptr)
		{
			button.window->winBringToTop();
		}
	}
}

GameWindow *CreateVoiceMuteButton(GameWindow *nameField, Int slot)
{
	if (nameField == nullptr || nameField->winGetParent() == nullptr || TheWindowManager == nullptr)
	{
		return nullptr;
	}
	MuteButton *button = nullptr;
	for (Int i = 0; i < MUTE_BUTTONS; ++i)
	{
		if (theMuteButtons[i].window != nullptr && theMuteButtons[i].nameField == nameField)
		{
			theMuteButtons[i].slot = slot;
			return theMuteButtons[i].window;
		}
		if (button == nullptr && theMuteButtons[i].window == nullptr)
		{
			button = &theMuteButtons[i];
		}
	}
	if (button == nullptr)
	{
		return nullptr;
	}

	Int x, y, width, height;
	nameField->winGetPosition(&x, &y);
	nameField->winGetSize(&width, &height);
	// A combo box keeps its list button at the right end.
	Int inset = 2;
	if (BitIsSet(nameField->winGetStyle(), GWS_COMBO_BOX) && GadgetComboBoxGetDropDownButton(nameField) != nullptr)
	{
		Int buttonWidth, buttonHeight;
		GadgetComboBoxGetDropDownButton(nameField)->winGetSize(&buttonWidth, &buttonHeight);
		inset += buttonWidth;
	}
	// Layouts are authored for a 600 pixel high screen and stretch with the resolution.
	const Int scaled = TheDisplay != nullptr ? MUTE_BUTTON_SIZE * (Int)TheDisplay->getHeight() / 600 : MUTE_BUTTON_SIZE;
	const Int size = max(8, min(scaled, height - 2));
	GameWindow *window = TheWindowManager->winCreate(nameField->winGetParent(), WIN_STATUS_ENABLED | WIN_STATUS_HIDDEN,
		x + width - inset - size, y + (height - size) / 2, size, size, muteButtonSystem);
	if (window == nullptr)
	{
		return nullptr;
	}
	window->winSetInputFunc(muteButtonInput);
	window->winSetDrawFunc(drawMuteButton);
	if (TheGameText != nullptr)
	{
		window->winSetTooltip(TheGameText->FETCH_OR_SUBSTITUTE("TOOLTIP:VoiceMute", L"Mute or unmute this player's voice"));
	}
	button->window = window;
	button->nameField = nameField;
	button->slot = slot;
	return window;
}

void SetVoiceMuteButtonSlot(GameWindow *button, Int slot)
{
	MuteButton *entry = button != nullptr ? findMuteButton(button) : nullptr;
	if (entry != nullptr)
	{
		entry->slot = slot;
	}
}

VoicePeerState VoiceChat::getPeerState(Int slot) const
{
	VoiceChatState &s = *m_state;
	if (slot < 0 || slot >= MAX_SLOTS)
	{
		return VOICE_PEER_NONE;
	}
	VoiceLock lock(s);
	const VoicePeer &peer = s.peers[slot];
	if (!peer.present || !peer.capable)
	{
		return VOICE_PEER_NONE;
	}
	if (peer.muted)
	{
		return VOICE_PEER_MUTED;
	}
	return timeGetTime() - peer.lastSpeechMs < TALKING_SHOWN_MS ? VOICE_PEER_TALKING : VOICE_PEER_SILENT;
}

void VoiceChat::setPeerMuted(Int slot, Bool muted)
{
	VoiceChatState &s = *m_state;
	if (slot < 0 || slot >= MAX_SLOTS)
	{
		return;
	}
	VoiceLock lock(s);
	VoicePeer &peer = s.peers[slot];
	if (!peer.present)
	{
		return;
	}
	peer.muted = muted;
	Int index = findMuted(s, peer.id);
	if (muted)
	{
		voiceJitterClear(peer.jitter);
		if (index < 0)
		{
			// A full list forgets its oldest player.
			if (s.mutedCount == MAX_MUTED)
			{
				memmove(s.mutedIds, s.mutedIds + 1, sizeof(VoicePeerID) * (MAX_MUTED - 1));
				--s.mutedCount;
			}
			s.mutedIds[s.mutedCount++] = peer.id;
		}
	}
	else if (index >= 0)
	{
		--s.mutedCount;
		memmove(s.mutedIds + index, s.mutedIds + index + 1, sizeof(VoicePeerID) * (s.mutedCount - index));
	}
}

void VoiceChat::update()
{
	VoiceChatState &s = *m_state;
	const UnsignedInt now = timeGetTime();
	updateMuteButtons();
	if (s.micTest != 0 && now - s.micTestMs > MIC_TEST_KEEP_MS)
	{
		setMicTest(FALSE);
	}
	{
		VoiceLock lock(s);
		if (now - s.lastRefreshMs >= PEER_REFRESH_MS)
		{
			s.lastRefreshMs = now;
			refreshPeers(s, now);
		}
		// The key is read with no peers too, so its held-for-text state follows the release.
		const Bool talkKey = isTalkKeyDown();
		s.keyDown = s.peerCount > 0 && talkKey;
		s.openMic = TheGlobalData->m_voiceOpenMic;
		s.mainTickMs = now;
		if (s.online)
		{
			sendHellos(s, now);
		}
	}

#if defined(GENONLINE)
	// The mesh sends on the main thread only, so the worker's online packets leave from here.
	for (;;)
	{
		QueuedPacket packet;
		{
			VoiceLock lock(s);
			if (s.outCount == 0)
			{
				break;
			}
			packet = s.outQueue[s.outHead];
			s.outHead = (s.outHead + 1) % OUT_QUEUE;
			--s.outCount;
		}
		GenOnlineForkVoiceSend(packet.id, packet.data, packet.len);
	}
#endif
}

void VoiceChat::onPacket(VoicePeerID sender, const UnsignedByte *data, Int len)
{
	handlePacket(*m_state, sender, data, len);
}

void VoiceChat::setLevels(Int receivePercent, Int transmitPercent, Bool micBoost)
{
	VoiceChatState &s = *m_state;
	InterlockedExchange(&s.receivePercent, std::clamp(receivePercent, 0, 200));
	InterlockedExchange(&s.transmitPercent, std::clamp(transmitPercent, 0, 200) * (micBoost ? MIC_BOOST : 1));
}

void VoiceChat::reloadLevels()
{
	OptionPreferences pref;
	setLevels(pref.getVoiceChatVolume(), pref.getVoiceChatMicGain(), pref.getVoiceMicBoostEnabled());
}

void VoiceChat::setMicTest(Bool on)
{
	VoiceChatState &s = *m_state;
	s.micTestMs = timeGetTime();
	if (InterlockedExchange(&s.micTest, on ? 1 : 0) != (on ? 1 : 0))
	{
		SetEvent(s.wake);
	}
}

Bool VoiceChat::isMicTest() const
{
	return m_state->micTest != 0;
}

Real VoiceChat::getMicLevel() const
{
	return (Real)m_state->micLevel / (Real)LEVEL_FULL;
}

void VoiceChat::draw()
{
	VoiceChatState &s = *m_state;
	if (TheDisplayStringManager == nullptr || TheFontLibrary == nullptr || TheDisplay == nullptr)
	{
		return;
	}

	// Entry 0 is the mark in front of the names.
	UnicodeString texts[ARRAY_SIZE(s.talkerStrings)];
	Color colors[ARRAY_SIZE(s.talkerStrings)];
	Int count = 1;
	{
		VoiceLock lock(s);
		const UnsignedInt now = timeGetTime();
		if (s.peerCount == 0)
		{
			return;
		}
		if (now - s.localSpeechMs < TALKING_SHOWN_MS)
		{
			texts[count] = s.localName;
			colors[count++] = s.localColor;
		}
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const VoicePeer &peer = s.peers[i];
			if (peer.present && peer.shown && now - peer.lastSpeechMs < TALKING_SHOWN_MS)
			{
				texts[count] = peer.name;
				colors[count++] = peer.color;
			}
		}
	}
	if (count == 1)
	{
		return;
	}
	texts[0] = L">>";
	colors[0] = GameMakeColor(255, 255, 255, 255);

	// The font is asked for on every draw, so a new resolution brings its own size.
	const Int pointSize = TheGlobalLanguageData != nullptr ? TheGlobalLanguageData->adjustFontSize(10) : 10;
	GameFont *font = TheFontLibrary->getFont("Arial", pointSize, TRUE);
	for (Int i = 0; i < count; ++i)
	{
		DisplayString *&string = s.talkerStrings[i];
		if (string == nullptr)
		{
			string = TheDisplayStringManager->newDisplayString();
		}
		string->setFont(font);
		string->setText(texts[i]);
	}

	// Each talker gets a line of its own, with the mark in front.
	const Color shadow = GameMakeColor(0, 0, 0, 255);
	DisplayString *mark = s.talkerStrings[0];
	Int markWidth, lineHeight;
	mark->getSize(&markWidth, &lineHeight);
	Int y = TheDisplay->getHeight() / 3;
	for (Int i = 1; i < count; ++i)
	{
		mark->draw(8, y, colors[0], shadow);
		s.talkerStrings[i]->draw(8 + markWidth + TALKER_GAP, y, colors[i], shadow);
		y += lineHeight;
	}
}

#endif // RTS_VOICE_CHAT

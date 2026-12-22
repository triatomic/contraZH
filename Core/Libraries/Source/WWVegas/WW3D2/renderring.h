/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#pragma once

#include <windows.h>
#include <atomic>
#include <malloc.h>
#include <new>
#include <string.h>
#include <thread>
#include <type_traits>

// A queue of calls that a thread of its own runs in order. Only one thread may record.
template <typename Target>
class RenderRingClass
{
public:
	explicit RenderRingClass(Target * object) : Object(object)
	{
		Ring = (char *)_aligned_malloc(RING_SIZE, ALIGNMENT);
		WakeEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
		DoneEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
		Thread = std::thread([this] { Run(); });
	}

	~RenderRingClass()
	{
		Stop();
		CloseHandle(WakeEvent);
		CloseHandle(DoneEvent);
		_aligned_free(Ring);
	}

	// Runs what is recorded and ends the thread.
	void Stop()
	{
		if (Thread.joinable())
		{
			Publish();
			Stopping.store(true);
			SetEvent(WakeEvent);
			Thread.join();
		}
	}

	// Records a call. It runs on the thread as call(object, copy of data).
	template <typename Call>
	void Push(const Call & call, const void * data = nullptr, unsigned size = 0)
	{
		static_assert(std::is_trivially_destructible<Call>::value, "nothing destroys a recorded call");
		const unsigned call_size = Align(sizeof(Call));
		const unsigned total = sizeof(HeaderStruct) + call_size + Align(size);
		if (total > RING_SIZE / 4)
		{
			Wait_For(Position);
			call(Object, data);
			return;
		}

		char * at = Reserve(total);
		HeaderStruct * header = (HeaderStruct *)at;
		header->Run = &Run_Call<Call>;
		header->Size = total;
		new (at + sizeof(HeaderStruct)) Call(call);
		if (size != 0)
		{
			memcpy(at + sizeof(HeaderStruct) + call_size, data, size);
		}
		Position += total;
		if (Position - Written.load(std::memory_order_relaxed) >= PUBLISH_BYTES)
		{
			Publish();
		}
	}

	// How far the calls are recorded.
	unsigned __int64 Get_Position() const { return Position; }

	// Hands the recorded calls to the thread.
	void Publish()
	{
		Written.store(Position);
		if (Asleep.load() && Asleep.exchange(false))
		{
			SetEvent(WakeEvent);
		}
	}

	// Waits until the thread ran every call before the position.
	void Wait_For(unsigned __int64 position)
	{
		if (Read.load(std::memory_order_acquire) >= position)
		{
			return;
		}
		Publish();
		for (int i = 0; i < SPINS; ++i)
		{
			if (Read.load(std::memory_order_acquire) >= position)
			{
				return;
			}
			YieldProcessor();
		}
		for (;;)
		{
			// Set each time round, as a message handler below may wait too.
			Awaited.store(position);
			if (Read.load() >= position)
			{
				break;
			}
			// A present in exclusive fullscreen can send messages to the window of this thread.
			if (MsgWaitForMultipleObjects(1, &DoneEvent, FALSE, INFINITE, QS_SENDMESSAGE) == WAIT_OBJECT_0 + 1)
			{
				MSG message;
				PeekMessage(&message, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
			}
		}
		Awaited.store(NOTHING_AWAITED);
	}

	static const unsigned RING_SIZE = 2 * 1024 * 1024;	// a larger ring pushes the game out of the cache

private:
	struct HeaderStruct
	{
		void (*Run)(void * call, Target * object);	// null for the unused end of the ring
		unsigned Size;
	};

	static const unsigned ALIGNMENT = 16;
	static const unsigned PUBLISH_BYTES = 4096;	// the threads share cache lines at every hand-over
	static const int SPINS = 2000;

	static unsigned Align(size_t size) { return ((unsigned)size + ALIGNMENT - 1) & ~(ALIGNMENT - 1); }

	template <typename Call>
	static void Run_Call(void * call, Target * object)
	{
		(*(Call *)call)(object, (char *)call + Align(sizeof(Call)));
	}

	// Returns room for a call in one piece, once the thread is far enough.
	char * Reserve(unsigned size)
	{
		const unsigned tail = RING_SIZE - (unsigned)(Position % RING_SIZE);
		if (size > tail)
		{
			Wait_For_Room(Position + tail);
			HeaderStruct * header = (HeaderStruct *)(Ring + Position % RING_SIZE);
			header->Run = nullptr;
			header->Size = tail;
			Position += tail;
		}
		Wait_For_Room(Position + size);
		return Ring + Position % RING_SIZE;
	}

	void Wait_For_Room(unsigned __int64 end)
	{
		if (end > KnownRead + RING_SIZE)
		{
			Wait_For(end - RING_SIZE);
			KnownRead = Read.load(std::memory_order_acquire);
		}
	}

	void Run()
	{
		Name_Thread();
		unsigned __int64 position = 0;
		int idle = 0;
		for (;;)
		{
			const unsigned __int64 end = Written.load(std::memory_order_acquire);
			if (end == position)
			{
				if (++idle < SPINS)
				{
					YieldProcessor();
					continue;
				}
				idle = 0;
				Asleep.store(true);
				if (Written.load() == position && !Stopping.load())
				{
					WaitForSingleObject(WakeEvent, INFINITE);
				}
				Asleep.store(false);
				if (Stopping.load() && Written.load() == position)
				{
					return;
				}
				continue;
			}
			idle = 0;
			while (position != end)
			{
				HeaderStruct * header = (HeaderStruct *)(Ring + position % RING_SIZE);
				if (header->Run != nullptr)
				{
					header->Run(header + 1, Object);
				}
				position += header->Size;
				if (position - Read.load(std::memory_order_relaxed) >= RING_SIZE / 16)
				{
					Read.store(position, std::memory_order_release);
				}
			}
			Read.store(position);
			if (position >= Awaited.load())
			{
				SetEvent(DoneEvent);
			}
		}
	}

	// Windows 7 has no such call.
	static void Name_Thread()
	{
		typedef HRESULT (WINAPI * SetDescriptionType)(HANDLE, PCWSTR);
		SetDescriptionType set_description = (SetDescriptionType)GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetThreadDescription");
		if (set_description != nullptr)
		{
			set_description(GetCurrentThread(), L"Render");
		}
	}

	static const unsigned __int64 NOTHING_AWAITED = ~0ui64;

	Target * Object;

	// Positions count bytes and never wrap. Only the recording thread moves Written, only the ring's thread moves Read.
	char * Ring;
	alignas(64) std::atomic<unsigned __int64> Written{0};
	alignas(64) std::atomic<unsigned __int64> Read{0};
	alignas(64) std::atomic<unsigned __int64> Awaited{NOTHING_AWAITED};
	std::atomic<bool> Asleep{false};
	std::atomic<bool> Stopping{false};
	alignas(64) unsigned __int64 Position = 0;
	unsigned __int64 KnownRead = 0;
	HANDLE WakeEvent;
	HANDLE DoneEvent;
	std::thread Thread;
};

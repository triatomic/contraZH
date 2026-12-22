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

// WBParallel.cpp -- persistent fork-join thread pool. See WBParallel.h.

#include "WWLib/WBParallel.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <float.h>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

namespace WBParallel
{

// --- worker count -----------------------------------------------------------

int workerCount()
{
	// Cached on first use. magic-statics make this initialization thread-safe
	// under C++11+, but workerCount() is in practice first touched from the UI
	// thread well before any parallelFor anyway.
	static const int s_count = []() -> int {
		const char *env = std::getenv("WB_PARALLEL");
		if (env && env[0] == '0' && env[1] == '\0')
			return 1;								// forced-serial A/B mode
		unsigned hc = std::thread::hardware_concurrency();
		if (hc == 0) hc = 1;						// unknown -> assume single core
		int n = (int)hc - 1;						// leave a core for the UI thread
		if (n < 1) n = 1;
		if (n > 8) n = 8;
		return n;
	}();
	return s_count;
}

// --- the pool ----------------------------------------------------------------
//
// A fixed set of (workerCount()-1) worker threads, which wait on a condition
// variable between calls. Each parallelFor publishes a job; the caller and every
// worker that wakes claim bands from it until none are left. The caller then
// waits only for the workers that joined, so one that wakes late costs nothing.

namespace {

// Set on a thread while it runs bands, so a nested parallelFor stays inline.
thread_local bool t_inBand = false;

#if defined(_M_IX86)
const unsigned int FP_MASK = _MCW_DN | _MCW_RC | _MCW_PC;
#else
const unsigned int FP_MASK = _MCW_DN | _MCW_RC;
#endif

struct Pool
{
	std::vector<std::thread>            threads;
	std::mutex                          mtx;
	std::condition_variable             wake;		// workers wait here for work
	std::condition_variable             done;		// caller waits here for completion

	// The job. Written under mtx while no worker is active.
	const std::function<void(int,int)> *body = nullptr;	// not owned, null when no job is open
	int                                 begin = 0;
	int                                 end = 0;
	int                                 bands = 0;
	unsigned int                        fpControl = 0;	// the caller's rounding and denormal mode
	unsigned long long                  generation = 0;	// bumped per parallelFor
	std::atomic<int>                    nextBand{0};	// bands claimed so far
	int                                 active = 0;		// workers inside the job, guarded by mtx
	std::exception_ptr                  error;			// first exception from any band
	bool                                stopping = false;

	~Pool() { stop(); }

	void runBands()
	{
		t_inBand = true;
		for (;;) {
			const int b = nextBand.fetch_add(1);
			if (b >= bands) break;
			const int total = end - begin;
			const int lo = begin + (int)((long long)total * b / bands);
			const int hi = begin + (int)((long long)total * (b + 1) / bands);
			try {
				(*body)(lo, hi);
			} catch (...) {
				// Record the first error; the caller rethrows after join.
				std::lock_guard<std::mutex> lk(mtx);
				if (!error) error = std::current_exception();
			}
		}
		t_inBand = false;
	}

	void workerLoop()
	{
		unsigned long long seen = 0;
		std::unique_lock<std::mutex> lk(mtx);
		for (;;) {
			wake.wait(lk, [&]{ return stopping || (body != nullptr && generation != seen); });
			if (stopping) return;
			seen = generation;
			++active;
			const unsigned int control = fpControl;
			lk.unlock();
			_controlfp(control, FP_MASK);
			runBands();
			lk.lock();
			if (--active == 0) done.notify_one();
		}
	}

	void ensureStarted(int workers)
	{
		if (!threads.empty() || stopping) return;
		for (int i = 0; i < workers; ++i)
			threads.emplace_back([this]{ workerLoop(); });
	}

	void stop()
	{
		{
			std::lock_guard<std::mutex> lk(mtx);
			if (stopping) return;
			stopping = true;
		}
		wake.notify_all();
		for (auto &t : threads)
			if (t.joinable()) t.join();
		threads.clear();
	}
};

Pool &pool()
{
	static Pool s_pool;
	return s_pool;
}

} // anonymous namespace

// --- parallelFor -------------------------------------------------------------

void parallelFor(int begin, int end, const std::function<void(int,int)>& body, int minPerBand)
{
	if (begin >= end) return;

	const int n = end - begin;
	const int count = workerCount();

	// A few bands per thread, so one slow band does not hold up the rest.
	const int bands = std::min(n / std::max(minPerBand, 1), count * 4);

	// Serial fast path: one thread, a range too small to be worth waking
	// threads for, or a call from inside a band.
	if (count <= 1 || bands <= 1 || t_inBand) {
		body(begin, end);
		return;
	}

	Pool &p = pool();

	// Only one parallelFor runs at a time (all callers are the UI thread, but
	// be explicit). Hold the dispatch lock for the whole call.
	static std::mutex s_dispatch;
	std::lock_guard<std::mutex> dispatch(s_dispatch);

	p.ensureStarted(count - 1);

	{
		std::lock_guard<std::mutex> lk(p.mtx);
		p.body = &body;
		p.begin = begin;
		p.end = end;
		p.bands = bands;
		p.fpControl = _controlfp(0, 0);
		p.error = nullptr;
		p.nextBand.store(0);
		++p.generation;
	}
	if (bands >= count) {
		p.wake.notify_all();
	} else {
		for (int i = 1; i < bands; ++i)
			p.wake.notify_one();
	}

	p.runBands();

	// Close the job, so a worker that wakes from here on finds nothing to join.
	std::exception_ptr err;
	{
		std::unique_lock<std::mutex> lk(p.mtx);
		p.done.wait(lk, [&]{ return p.active == 0; });
		p.body = nullptr;
		err = p.error;
		p.error = nullptr;
	}
	if (err) std::rethrow_exception(err);
}

void shutdown()
{
	pool().stop();
}

} // namespace WBParallel

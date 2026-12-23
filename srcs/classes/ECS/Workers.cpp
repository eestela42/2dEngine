#include <classes/ECS/Workers.hpp>

#if defined(__x86_64__) || defined(__i386__)
# include <immintrin.h>
# define RELAX()	_mm_pause()
#else
# define RELAX()	std::this_thread::yield()
#endif

/*
A tick is many short jobs, one after the other: a thread that waits for the next one looks for it
a moment before it sleeps. Between two ticks of the game, everybody sleeps.
*/
#define SPINS	4000

/*
The ticket is job (32 bits) | next task (16) | tasks (16).
A task is taken by changing the whole value at once: a thread that is late, with the ticket of an old job,
can not take a task of the new one.
*/
#define TASKS(ticket)	((int)((ticket) & 0xFFFF))
#define NEXT(ticket)	((int)((ticket) >> 16 & 0xFFFF))
#define JOB(ticket)		((uint32_t)((ticket) >> 32))

/* Until there is no task left. The job can not be replaced while one of its tasks is not done. */
static void	take_tasks(t_workers *workers)
{
	uint64_t ticket = workers->ticket.load(std::memory_order_acquire);

	while (NEXT(ticket) < TASKS(ticket))
	{
		void	(*run)(void *, int) = workers->run.load(std::memory_order_relaxed);
		void	*ctx = workers->ctx.load(std::memory_order_relaxed);

		if (!workers->ticket.compare_exchange_weak(ticket, ticket + (1 << 16), std::memory_order_acq_rel))
			continue;		// ticket has the new value
		run(ctx, NEXT(ticket));
		workers->done.fetch_add(1, std::memory_order_release);
		ticket = workers->ticket.load(std::memory_order_acquire);
	}
}

static void	worker_loop(t_workers *workers)
{
	uint32_t seen = 0;

	while (!workers->stop)
	{
		for (int i = 0; i < SPINS && JOB(workers->ticket.load(std::memory_order_acquire)) == seen; i++)
			RELAX();
		if (JOB(workers->ticket.load(std::memory_order_acquire)) == seen)
		{
			std::unique_lock<std::mutex> lock(workers->mutex);
			workers->asleep++;
			workers->wake.wait(lock, [&]() { return workers->stop || JOB(workers->ticket.load()) != seen; });
			workers->asleep--;
		}
		seen = JOB(workers->ticket.load(std::memory_order_acquire));
		take_tasks(workers);
	}
}

static void	start(t_workers *workers)
{
	const int count = workers->wanted > 0 ? workers->wanted : (int)std::thread::hardware_concurrency();

	for (int i = 1; i < count; i++)
		workers->threads.emplace_back(worker_loop, workers);
}

void	workers_stop(t_workers *workers)
{
	{
		std::lock_guard<std::mutex> lock(workers->mutex);
		workers->stop = true;
	}
	workers->wake.notify_all();
	for (std::thread &thread : workers->threads)
		thread.join();
	workers->threads.clear();
}

void	workers_run(t_workers *workers, int tasks, void (*run)(void *ctx, int task), void *ctx)
{
	if (tasks > 1 && workers->wanted != 1 && workers->threads.empty())
		start(workers);				// the first time there is enough work
	if (tasks <= 1 || workers->threads.empty())
	{
		for (int i = 0; i < tasks; i++)
			run(ctx, i);
		return;
	}

	workers->run.store(run, std::memory_order_relaxed);
	workers->ctx.store(ctx, std::memory_order_relaxed);
	workers->done.store(0, std::memory_order_relaxed);
	int asleep;
	{
		/* with the mutex, or a thread could check the ticket, miss this one, then sleep */
		std::lock_guard<std::mutex> lock(workers->mutex);
		const uint64_t job = JOB(workers->ticket.load(std::memory_order_relaxed)) + 1u;
		workers->ticket.store((job & 0xFFFFFFFFu) << 32 | (uint64_t)tasks, std::memory_order_release);
		asleep = workers->asleep;
	}
	/* only who is useful: to wake a thread costs more than a small task */
	for (int i = 0; i < asleep && i < tasks - 1; i++)
		workers->wake.notify_one();
	take_tasks(workers);
	for (int i = 0; workers->done.load(std::memory_order_acquire) < tasks; i++)
		if (i < SPINS)
			RELAX();
		else
			std::this_thread::yield();		// more threads than free cores: let them finish
}

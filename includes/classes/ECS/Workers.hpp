#ifndef ECS_WORKERS_HPP
#define ECS_WORKERS_HPP

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

/*
The threads that share the work of a tick.

	workers_for(workers, count, 4096, [&](int begin, int end) {
		for (int i = begin; i < end; i++)
			...
	});

The work is cut in tasks of `grain`, and each thread takes the next one until there is none left.
It returns when everything is done. Small works stay on the calling thread: they would cost more to share.

RULE: the result never depends on the number of threads. A task only writes what belongs to it,
and nobody reads what another task of the same call writes. No ecs_random in a task: see ecs_random_of.
*/
typedef struct s_workers
{
	std::vector<std::thread>	threads;		// the calling thread works too, it is not in the list
	int							wanted;			// threads in all, 0: as many as the CPU has

	/* the current job. ticket: its number, the next task and how many there are, in one value (see Workers.cpp) */
	std::atomic<uint64_t>		ticket;
	std::atomic<void			(*)(void *ctx, int task)>	run;
	std::atomic<void *>			ctx;
	std::atomic<int>			done;

	std::mutex					mutex;			// only for the threads that sleep
	std::condition_variable		wake;
	int							asleep;			// behind the mutex
	std::atomic<bool>			stop;
}	t_workers;

#define WORKERS_MAX_TASKS	65535

void	workers_stop(t_workers *workers);
void	workers_run(t_workers *workers, int tasks, void (*run)(void *ctx, int task), void *ctx);

template <typename F>
void	workers_for(t_workers *workers, int count, int grain, F work)
{
	struct s_job { F *work; int count; int grain; } job = {&work, count, grain};
	const int tasks = (count + grain - 1) / grain;

	if (tasks > WORKERS_MAX_TASKS)
		return workers_for(workers, count, grain * 2, work);
	workers_run(workers, tasks, [](void *ctx, int task) {
		const s_job *job = (const s_job *)ctx;
		(*job->work)(task * job->grain, std::min(job->count, (task + 1) * job->grain));
	}, &job);
}

#endif

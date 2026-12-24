#include "Driver.hpp"
#include "Context.hpp"
#include <classes/Gpu/Compute.hpp>

#include <cstdint>
#include <cstdio>
#include <vector>

#define GROUPS	64
#define GROUP	256
#define RUNS	500

static GLuint	make_output(int count)
{
	GLuint buffer;

	glCreateBuffers(1, &buffer);
	glNamedBufferStorage(buffer, count * sizeof(uint32_t), NULL, GL_DYNAMIC_STORAGE_BIT);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, buffer);
	return buffer;
}

/* GL_TIMESTAMP before and after some work, next to GL_TIME_ELAPSED on the same work */
static void	check_timers()
{
	const GLuint	program = load_compute("shaders/crowd/common.glsl", "bench/gpu/driver.glsl", "#define WORK 3000u\n");
	const GLuint	output = make_output(GROUPS * GROUP);
	GLuint			stamps[2], elapsed;
	GLuint64		times[3];

	glCreateQueries(GL_TIMESTAMP, 2, stamps);
	glCreateQueries(GL_TIME_ELAPSED, 1, &elapsed);
	glUseProgram(program);
	glQueryCounter(stamps[0], GL_TIMESTAMP);
	glBeginQuery(GL_TIME_ELAPSED, elapsed);
	for (int i = 0; i < 20; i++)
	{
		glDispatchCompute(GROUPS, 1, 1);
		glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
	}
	glEndQuery(GL_TIME_ELAPSED);
	glQueryCounter(stamps[1], GL_TIMESTAMP);
	for (int i = 0; i < 2; i++)
		glGetQueryObjectui64v(stamps[i], GL_QUERY_RESULT, &times[i]);
	glGetQueryObjectui64v(elapsed, GL_QUERY_RESULT, &times[2]);
	/* the smallest bit that is used: a float keeps 24 bits of a number */
	printf("timers: GL_TIMESTAMP %llu then %llu (steps of %llu ns), GL_TIME_ELAPSED %llu ns\n",
		(unsigned long long)times[0], (unsigned long long)times[1],
		(unsigned long long)((times[0] | times[1]) & -(times[0] | times[1])), (unsigned long long)times[2]);
	glDeleteQueries(2, stamps);
	glDeleteQueries(1, &elapsed);
	glDeleteBuffers(1, &output);
	glDeleteProgram(program);
}

/* Each invocation counts the ones before it. 0 is expected everywhere */
static void	check_memory(const char *name, const char *define)
{
	const GLuint			program = load_compute("shaders/crowd/common.glsl", "bench/gpu/driver.glsl", define);
	const GLuint			output = make_output(GROUPS * GROUP);
	std::vector<uint32_t>	errors(GROUPS * GROUP);
	int						wrong_runs = 0, wrong = 0;

	glUseProgram(program);
	for (int run = 0; run < RUNS; run++)
	{
		int found = 0;

		glDispatchCompute(GROUPS, 1, 1);
		glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
		glGetNamedBufferSubData(output, 0, errors.size() * sizeof(uint32_t), errors.data());
		for (uint32_t error : errors)
			found += error != 0;
		wrong += found;
		wrong_runs += found > 0;
	}
	printf("%s: %d wrong runs of %d, %d wrong values\n", name, wrong_runs, RUNS, wrong);
	glDeleteBuffers(1, &output);
	glDeleteProgram(program);
}

void	check_driver()
{
	check_timers();
	check_memory("shared memory, barrier()", "#define SHARED\n");
	check_memory("shared memory, memoryBarrierShared() and barrier()", "#define SHARED\n#define MORE_BARRIER\n");
	check_memory("no shared memory", "#define ALONE\n");
}

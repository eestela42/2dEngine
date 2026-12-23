/*
The test runner: ./run_tests [-v] [--list] [name...]
	name	only the tests whose name contains one of these words
	-v		show the log of every test, not only of the failed ones
	--list	the names of the tests, without running them

Everything is also written in headless/tests/report.log.
Run it from the root of the repository (make test does).
*/
#include "test.hpp"

#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

#define TEST_PARAMS_DIR		"tests/params/"
#define TEST_REPORT_DIR		"headless/tests"
#define TEST_REPORT			TEST_REPORT_DIR "/report.log"

typedef struct s_test_entry
{
	std::string	name;
	std::string	file;
	int			line;
	t_test		function;
	const char	*bug;			// KNOWN_BUG, else NULL
}	t_test_entry;

static std::vector<t_test_entry>	&registry()
{
	static std::vector<t_test_entry> tests;
	return tests;
}

TestRegister::TestRegister(const char *name, const char *file, int line, t_test test, const char *bug)
{
	registry().push_back({name, file, line, test, bug});
}

bool	(*g_test_setup)(void) = NULL;

/* what the running test wrote */
static std::vector<std::string>	g_failures;
static std::vector<std::string>	g_logs;

void	test_fail(const char *file, int line, const std::string &message)
{
	g_failures.push_back(std::string(file) + ":" + std::to_string(line) + ": " + message);
}

void	test_log(const char *format, ...)
{
	char	line[1024];
	va_list	args;

	va_start(args, format);
	vsnprintf(line, sizeof(line), format, args);
	va_end(args);
	g_logs.push_back(line);
}

Params	test_params(const std::string &file, const std::string &extra)
{
	Params		params;
	std::string	error;

	if (!params.loadFile(TEST_PARAMS_DIR "base.conf", error)
		|| (!file.empty() && !params.loadFile(TEST_PARAMS_DIR + file, error))
		|| (!extra.empty() && !params.loadText(extra, error, "test_params extra")))
	{
		test_fail(__FILE__, __LINE__, "test_params: " + error);
		throw TestStop();
	}
	return params;
}

std::ostream	&operator<<(std::ostream &out, const glm::vec2 &v)
{
	return out << "(" << v.x << " " << v.y << ")";
}

/* ---------------------------------------------------------------- runner */

/* prints on the terminal, and always in the report */
static void	say(std::ofstream &report, bool on_terminal, const std::string &line)
{
	if (on_terminal)
		printf("%s\n", line.c_str());
	report << line << '\n';
}

static bool	wanted(const std::string &name, const std::vector<std::string> &filters)
{
	if (filters.empty())
		return true;
	for (const std::string &filter : filters)
		if (name.find(filter) != std::string::npos)
			return true;
	return false;
}

int	main(int ac, char **av)
{
	bool						verbose = false;
	bool						list = false;
	std::vector<std::string>	filters;

	for (int i = 1; i < ac; i++)
	{
		if (!strcmp(av[i], "-v"))
			verbose = true;
		else if (!strcmp(av[i], "--list"))
			list = true;
		else
			filters.push_back(av[i]);
	}

	std::vector<t_test_entry> tests = registry();
	std::stable_sort(tests.begin(), tests.end(),
		[](const t_test_entry &a, const t_test_entry &b)
		{ return a.file != b.file ? a.file < b.file : a.line < b.line; });
	tests.erase(std::remove_if(tests.begin(), tests.end(),
		[&](const t_test_entry &test) { return !wanted(test.name, filters); }), tests.end());

	if (list)
	{
		for (const t_test_entry &test : tests)
			printf("%-45s %s:%d\n", test.name.c_str(), test.file.c_str(), test.line);
		return 0;
	}
	if (tests.empty())
	{
		fprintf(stderr, "no test matches\n");
		return 1;
	}
	if (!std::filesystem::exists(TEST_PARAMS_DIR "base.conf"))
	{
		fprintf(stderr, "run the tests from the root of the repository (" TEST_PARAMS_DIR "base.conf not found)\n");
		return 1;
	}

	if (g_test_setup && !g_test_setup())
	{
		printf("SKIPPED: nothing was tested\n");
		return 0;
	}

	std::error_code err;
	std::filesystem::create_directories(TEST_REPORT_DIR, err);
	std::ofstream report(TEST_REPORT);

	std::vector<std::string>	failed, bugs;
	const auto					all_start = std::chrono::steady_clock::now();

	for (const t_test_entry &test : tests)
	{
		g_failures.clear();
		g_logs.clear();

		/* what the engine prints goes in the log of the test */
		std::ostringstream	engine;
		std::streambuf		*terminal = std::cout.rdbuf(engine.rdbuf());
		const auto			start = std::chrono::steady_clock::now();

		try
		{
			test.function();
		}
		catch (const TestStop &)
		{
		}
		catch (const std::exception &e)
		{
			g_failures.push_back(std::string("exception: ") + e.what());
		}
		catch (...)
		{
			g_failures.push_back("unknown exception");
		}
		std::cout.rdbuf(terminal);

		const double	seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		const bool		known = test.bug && !g_failures.empty();
		if (test.bug && !known)
			g_failures.push_back("the bug is not there any more, make it a TEST: " + std::string(test.bug));
		const bool		ok = g_failures.empty();
		char			line[256];

		snprintf(line, sizeof(line), "  %-4s  %-45s %6.2f s", ok ? "ok" : known ? "BUG" : "FAIL", test.name.c_str(), seconds);
		say(report, true, line);
		for (const std::string &failure : g_failures)
			say(report, true, "        " + failure);
		for (const std::string &log : g_logs)
			say(report, verbose || !ok, "        | " + log);
		std::istringstream engine_lines(engine.str());
		for (std::string engine_line; std::getline(engine_lines, engine_line); )
			say(report, verbose, "        [engine] " + engine_line);
		if (known)
			bugs.push_back(test.name + ": " + test.bug);
		else if (!ok)
			failed.push_back(test.name);
		fflush(stdout);
	}

	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - all_start).count();
	char line[256];
	snprintf(line, sizeof(line), "\n%zu tests, %zu passed, %zu failed, %.1f s   (report: " TEST_REPORT ")",
		tests.size(), tests.size() - failed.size() - bugs.size(), failed.size(), seconds);
	say(report, true, line);
	for (const std::string &bug : bugs)
		say(report, true, "  known bug: " + bug);
	for (const std::string &name : failed)
		say(report, true, "  failed: " + name);
	return failed.empty() ? 0 : 1;
}

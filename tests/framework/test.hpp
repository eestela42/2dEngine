#ifndef TEST_HPP
#define TEST_HPP

#include <classes/Params.hpp>
#include <classes/Game/Simulation.hpp>

#include <cmath>
#include <ostream>
#include <sstream>
#include <string>

/*
A small test framework. A test is a function in any .cpp of tests/:

	TEST(entities_chase_the_player)
	{
		Simulation sim(test_params("open_field.conf", "entity = 20 0"));
		REQUIRE(sim.waitForChunks());

		sim.frames(60);
		CHECK_NEAR(sim.entityPositions()[0].x, 10, 0.01);
	}

	CHECK(...), CHECK_EQ(a, b), CHECK_LT(a, b), CHECK_NEAR(value, expected, tolerance)...
				a failure is written down, the test goes on
	REQUIRE(...)
				a failure stops the test
	test_log("player at %f", x)
				a line in the log of the test, shown when it fails (always with -v)

See tests/README.md.
*/

typedef void	(*t_test)(void);

/* a TEST(...) registers itself, nothing else to do */
struct TestRegister
{
	TestRegister(const char *name, const char *file, int line, t_test test, const char *bug = NULL);
};

/*
What must be ready before the first test, for a program that has its own (tests/gpu/). NULL: nothing.
false: these tests cannot run on this machine. It says why, and nothing is run.
*/
extern bool	(*g_test_setup)(void);

/* thrown by REQUIRE to stop the test */
struct TestStop {};

void	test_fail(const char *file, int line, const std::string &message);
void	test_log(const char *format, ...) __attribute__((format(printf, 1, 2)));

/* the parameters of a test: the defaults, then tests/params/base.conf,
   then tests/params/<file> when given, then the lines of extra */
Params	test_params(const std::string &file = "", const std::string &extra = "");

/* glm::vec2 in the messages of CHECK_EQ and the others */
std::ostream	&operator<<(std::ostream &out, const glm::vec2 &v);

#define TEST(name) \
	static void test_##name(void); \
	static TestRegister test_register_##name(#name, __FILE__, __LINE__, test_##name); \
	static void test_##name(void)

/*
A test that fails because of a bug that is known. It is said at each run, but the run is still good.
When it passes the run fails: the bug is fixed, so it must become a TEST.

	KNOWN_BUG(name, "what is wrong")
*/
#define KNOWN_BUG(name, bug) \
	static void test_##name(void); \
	static TestRegister test_register_##name(#name, __FILE__, __LINE__, test_##name, bug); \
	static void test_##name(void)

#define CHECK(condition) \
	do { if (!(condition)) test_fail(__FILE__, __LINE__, "CHECK(" #condition ")"); } while (0)

#define REQUIRE(condition) \
	do { if (!(condition)) { test_fail(__FILE__, __LINE__, "REQUIRE(" #condition ")"); throw TestStop(); } } while (0)

/* compares two values, and writes both when it fails */
#define TEST_COMPARE_(a, op, b) \
	do { \
		const auto test_a_ = (a); \
		const auto test_b_ = (b); \
		if (!(test_a_ op test_b_)) { \
			std::ostringstream test_message_; \
			test_message_ << "CHECK(" #a " " #op " " #b "): " << test_a_ << " " #op " " << test_b_ << " is false"; \
			test_fail(__FILE__, __LINE__, test_message_.str()); \
		} \
	} while (0)

#define CHECK_EQ(a, b)	TEST_COMPARE_(a, ==, b)
#define CHECK_NE(a, b)	TEST_COMPARE_(a, !=, b)
#define CHECK_LT(a, b)	TEST_COMPARE_(a, <, b)
#define CHECK_LE(a, b)	TEST_COMPARE_(a, <=, b)
#define CHECK_GT(a, b)	TEST_COMPARE_(a, >, b)
#define CHECK_GE(a, b)	TEST_COMPARE_(a, >=, b)

/* also fails on NaN */
#define CHECK_NEAR(value, expected, tolerance) \
	do { \
		const double test_v_ = (value), test_e_ = (expected), test_t_ = (tolerance); \
		if (!(std::fabs(test_v_ - test_e_) <= test_t_)) { \
			std::ostringstream test_message_; \
			test_message_ << "CHECK_NEAR(" #value ", " #expected ", " #tolerance "): got " << test_v_; \
			test_fail(__FILE__, __LINE__, test_message_.str()); \
		} \
	} while (0)

#endif

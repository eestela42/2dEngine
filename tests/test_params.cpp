/*
The parameters file: what it overrides, what it refuses.
*/
#include "framework/test.hpp"

#include <filesystem>
#include <fstream>

static std::string	written(const Params &params, bool commented = false)
{
	std::ostringstream text;
	params.write(text, commented);
	return text.str();
}

TEST(params_without_file_are_the_defaults)
{
	Params		params;
	std::string	error;

	REQUIRE(params.loadText("", error));
	CHECK_EQ(written(params), written(Params()));
}

TEST(params_change_only_what_they_name)
{
	Params		params;
	std::string	error;

	REQUIRE(params.loadText(
		"world.seed = 42\n"
		"player.start = 10 -5\n"
		"objects.entity_model = object3d/sheep.obj\n", error));
	CHECK_EQ(params.world_seed, 42);
	CHECK_EQ(params.player_start, glm::vec2(10, -5));
	CHECK_EQ(params.objects_entity_model, std::string("object3d/sheep.obj"));

	Params defaults;
	CHECK_EQ(params.world_render_distance, defaults.world_render_distance);
	CHECK_EQ(params.entities_count, defaults.entities_count);
	CHECK_EQ(params.objects_player_model, defaults.objects_player_model);
}

TEST(params_accept_comments_spaces_and_commas)
{
	Params		params;
	std::string	error;

	REQUIRE(params.loadText(
		"# a comment\n"
		"\n"
		"   entities.count   =   7     # seven of them\n"
		"player.start = 1.5, 2\n"
		"player.collision = no\n"
		"objects.player_model = \"object3d/my#model.obj\"\n", error));
	CHECK_EQ(params.entities_count, 7);
	CHECK_EQ(params.player_start, glm::vec2(1.5f, 2));
	CHECK_EQ(params.player_collision, false);
	CHECK_EQ(params.objects_player_model, std::string("object3d/my#model.obj"));
}

TEST(params_entity_lines_add_up)
{
	Params		params;
	std::string	error;

	REQUIRE(params.loadText("entity = 1 2\nentity = 3 4\nentity = -5 6\n", error));
	REQUIRE(params.entities_at.size() == 3);
	CHECK_EQ(params.entities_at[0], glm::vec2(1, 2));
	CHECK_EQ(params.entities_at[2], glm::vec2(-5, 6));
}

TEST(params_refuse_an_unknown_name_with_its_line)
{
	Params		params;
	std::string	error;

	CHECK(!params.loadText("world.seed = 1\nwrold.seed = 2\n", error, "my.conf"));
	test_log("error: %s", error.c_str());
	CHECK(error.find("my.conf:2:") != std::string::npos);
	CHECK(error.find("wrold.seed") != std::string::npos);
}

TEST(params_refuse_bad_values)
{
	const char *bad[] = {
		"world.render_distance = far",
		"world.render_distance = 0",
		"world.stone_percent = 101",
		"entities.count = -1",
		"player.start = 1",
		"player.start = 1 2 3",
		"player.collision = maybe",
		"player.speed = nan",
		"no equal sign",
	};

	for (const char *line : bad)
	{
		Params		params;
		std::string	error;

		if (params.loadText(line, error))
			test_fail(__FILE__, __LINE__, std::string("accepted: ") + line);
		else
			test_log("%-30s -> %s", line, error.c_str());
	}
}

TEST(params_written_then_read_are_the_same)
{
	Params		params;
	Params		copy;
	std::string	error;

	REQUIRE(params.loadText("world.seed = 7\nplayer.speed = 0.25\nentity = 1 2\nentity = 3 4\n"
		"objects.model_scale = 1.5\n", error));
	REQUIRE(copy.loadText(written(params), error));
	CHECK_EQ(written(copy), written(params));
}

TEST(params_example_file_is_up_to_date)
{
	std::ifstream		file("params.example.conf");
	std::ostringstream	text;

	REQUIRE(file.is_open());
	text << file.rdbuf();
	if (text.str() != written(Params(), true))
		test_fail(__FILE__, __LINE__, "params.example.conf is not the defaults any more: run make params-example");

	Params		params;
	std::string	error;
	CHECK(params.loadFile("params.example.conf", error));
	CHECK_EQ(written(params), written(Params()));
}

TEST(params_test_files_all_load)
{
	for (const auto &entry : std::filesystem::directory_iterator("tests/params"))
	{
		Params		params;
		std::string	error;

		if (!params.loadFile(entry.path().string(), error))
			test_fail(__FILE__, __LINE__, error);
	}
}

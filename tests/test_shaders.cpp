/*
The numbers that are in the C++ and in the shaders: a shader can not include a .hpp, so they are written twice.
To add one: a line in the list.
*/
#include "framework/test.hpp"

#include <classes/Game/CrowdPoses.hpp>
#include <classes/Game/EntityModels.hpp>
#include <classes/Game/Skeleton.hpp>
#include <classes/Game/Sun.hpp>
#include <classes/Game/Surface.hpp>
#include <fstream>
#include <regex>
#include <sstream>

static const struct
{
	const char	*file;
	const char	*name;		// const int NAME = 4; or const float NAME = 4.0f;
	double		value;
}	g_shared[] = {
	{"shaders/sun.glsl",				"SUN_MAPS",		SUN_MAPS},
	{"shaders/player/bones.glsl",		"BONES",		BONE_COUNT},
	{"shaders/ragdoll/bones.glsl",		"BONES",		WALKER_BONES},
	{"shaders/entity/animation.glsl",	"SWING_ANGLE",	WALKER_SWING_ANGLE},
	{"shaders/entity/pose.glsl",		"POSE_MAX",		CROWD_POSE_MAX},
	{"shaders/entity_cull/view.glsl",	"DETAIL_FULL",		DETAIL_FULL},
	{"shaders/entity_cull/view.glsl",	"DETAIL_SIMPLE",	DETAIL_SIMPLE},
	{"shaders/entity_cull/view.glsl",	"DETAIL_IMPOSTOR",	DETAIL_IMPOSTOR},
	{"shaders/impostor/size.glsl",		"IMPOSTOR_CELL",	IMPOSTOR_CELL},
	{"shaders/impostor/size.glsl",		"IMPOSTOR_TURNS",	IMPOSTOR_TURNS},
	{"shaders/impostor/size.glsl",		"IMPOSTOR_HEIGHTS",	IMPOSTOR_HEIGHTS},
	{"shaders/impostor/size.glsl",		"IMPOSTOR_SWINGS",	IMPOSTOR_SWINGS},
	{"shaders/block.glsl",				"DIRT_IMAGE",	SURFACE_DIRT},
	{"shaders/block.glsl",				"STONE_IMAGE",	SURFACE_STONE},
};

TEST(shaders_have_the_same_numbers_as_the_code)
{
	for (const auto &shared : g_shared)
	{
		std::ifstream		file(shared.file);
		std::stringstream	text;
		std::smatch			found;

		text << file.rdbuf();
		const std::string	code = text.str();
		test_log("%s in %s", shared.name, shared.file);
		REQUIRE(std::regex_search(code, found, std::regex("const \\w+ " + std::string(shared.name) + "\\s*=\\s*([0-9.]+)")));
		CHECK_NEAR(std::stod(found[1]), shared.value, 1e-6);
	}
}

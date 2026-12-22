#ifndef PARAMS_HPP
#define PARAMS_HPP

#include <classes/ECS/ECS.hpp>
#include <classes/Game/Guns.hpp>
#include <classes/Game/Look.hpp>
#include <classes/Game/Ragdoll.hpp>
#include <classes/Game/Sun.hpp>
#include <glm/glm.hpp>
#include <ostream>
#include <string>
#include <vector>

#define PARAMS_DEFAULT_FILE	"params.conf"

/*
The starting conditions of the game, of the headless program and of the tests.

The values written below are the defaults. A parameters file overrides some of them,
everything it does not name keeps its default:

	# a comment
	world.seed = 42
	player.start = 10 -5        (x z)
	entity = 3 4                (can be repeated: one more entity at x z)
	look.fog_color = 0.2 0.2 0.3        (red green blue, 0 to 1)

A program loads, in this order: the defaults, then the file given with --params <file>,
or params.conf when it exists. --dump-params prints every parameter with its value.

To add a parameter: add its field below, then one line in Params::fields() (Params.cpp).
Parsing, checking, writing and --dump-params come with it.
*/
struct Params
{
	/* world */
	long					world_seed = 0;
	int						world_render_distance = 16;
	int						world_stone_percent = 5;

	/* player */
	glm::vec2				player_start = glm::vec2(0.0f, 0.0f);
	float					player_speed = 0.10f;
	float					player_sprint = 20.0f;
	float					player_collision_radius = 0.2f;
	bool					player_collision = true;

	/* camera, when it follows the player */
	float					camera_distance = 11.0f;
	float					camera_pitch = 42.0f;
	float					camera_yaw = 0.0f;
	float					camera_fov = 45.0f;

	/* the defaults of these are written where they are used: GunList.cpp, ECS.hpp, Sun.hpp, Look.hpp */
	t_gun_info				guns[GUN_COUNT];
	t_ecs_settings			ecs;
	t_ragdoll_settings		ragdolls;
	t_sun					sun;
	int						shadow_map_size = 4096;
	t_look					look;

	/* gas */
	int						gas_clouds = 24;
	float					gas_cloud_height = 160.0f;
	glm::vec2				gas_wind = glm::vec2(0.6f, 0.25f);

	/* entities (walkers of the ECS) */
	int						entities_count = 100;
	float					entities_radius = 60.0f;
	std::vector<glm::vec2>	entities_at;

	/* frames (the ECS runs at ECS_TICK_RATE) */
	int						run_fps = 60;

	/* 3D objects */
	std::string				objects_player_model = "character";
	float					objects_model_scale = 0.10f;

	/* headless program */
	float					headless_seconds = 10.0f;

	/* --- */

	Params();

	enum e_type { INT, LONG, FLOAT, BOOL, STRING, VEC2, VEC2_LIST, VEC3 };

	struct Field
	{
		std::string	key;
		e_type		type;
		void		*value;
		const char	*help;
		double		min;
		double		max;
	};

	/* Every parameter: its name in the file, its type, where it is stored, what it does */
	std::vector<Field>	fields();

	/* Each returns false with a message in error, the values read before the error stay set */
	bool	set(const std::string &key, const std::string &value, std::string &error);
	bool	loadText(const std::string &text, std::string &error, const std::string &origin = "text");
	bool	loadFile(const std::string &path, std::string &error);

	/* key = value lines, in the file format; commented: every line starts with # */
	void	write(std::ostream &out, bool commented = false) const;

	/*
	The parameters of a program, from its command line:
		--params <file>   load that file, which must exist
		--dump-params     print every parameter and its value, then stop
	Without --params, params.conf is loaded when it exists.
	The other arguments are left in rest.
	Returns false when the program must stop now, with exit_code.
	*/
	static bool	fromCommandLine(int ac, char **av, Params &params,
					std::vector<std::string> &rest, int &exit_code);
};

#endif

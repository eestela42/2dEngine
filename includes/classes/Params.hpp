#ifndef PARAMS_HPP
#define PARAMS_HPP

#include <classes/ECS/ECS.hpp>
#include <classes/Game/Camera.hpp>
#include <classes/Game/Gas.hpp>
#include <classes/Game/GunList.hpp>
#include <classes/Game/Look.hpp>
#include <classes/Game/PlayerSettings.hpp>
#include <classes/Game/Ragdoll.hpp>
#include <classes/Game/Sun.hpp>
#include <classes/World/WorldSettings.hpp>
#include <glm/glm.hpp>
#include <ostream>
#include <string>
#include <vector>

#define PARAMS_DEFAULT_FILE	"params.conf"
#define ENTITIES_LIMIT		2000000		// on the GPU. The CPU stops at ECS_MAX_ENTITIES

/*
The starting conditions of the game, of the headless program and of the tests.

The defaults are written once: below, or in the settings struct of the part that uses them
(the parts do not know Params, they only receive their struct). A parameters file overrides some of them,
everything it does not name keeps its default:

	# a comment
	world.seed = 42
	player.start = 10 -5        (x z)
	entity = 3 4                (can be repeated: one more entity at x z)
	look.fog_color = 0.2 0.2 0.3        (red green blue, 0 to 1)

A program loads, in this order: the defaults, then the file given with --params <file>,
or params.conf when it exists. --dump-params prints every parameter with its value.

To add a parameter: add its field in the struct of its part (or below), then one line in Params::fields() (Params.cpp).
Parsing, checking, writing and --dump-params come with it.
*/
struct Params
{
	/* each part has its struct, with its defaults */
	t_world_settings		world;				// World/WorldSettings.hpp
	t_player_settings		player;				// Game/PlayerSettings.hpp
	t_camera_settings		camera;				// Game/Camera.hpp
	t_gun_info				guns[GUN_COUNT];	// Game/GunList.cpp
	t_ecs_settings			ecs;				// ECS/ECS.hpp
	t_ragdoll_settings		ragdolls;			// Game/Ragdoll.hpp
	t_sun					sun;				// Game/Sun.hpp
	t_look					look;				// Game/Look.hpp
	t_gas_settings			gas;				// Game/Gas.hpp

	int						shadow_map_size = 4096;

	/* entities (walkers of the ECS) */
	int						entities_count = 100;
	bool					entities_gpu = true;	// the window only: headless has no GPU
	int						entities_max = 65536;	// walkers at once on the GPU
	float					entities_radius = 60.0f;
	std::vector<glm::vec2>	entities_at;

	/* frames (the ECS runs at ECS_TICK_RATE) */
	int						run_fps = 60;
	bool					run_vsync = true;
	float					run_seconds = 0;	// then the window closes and prints its times, 0: never
	int						run_fight = 0;		// see Game::fight
	float	run_walk = 0;
	std::string				run_picture = "";	// file (.ppm) of the last image, when run_seconds is over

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

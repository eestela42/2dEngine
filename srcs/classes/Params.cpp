#include <classes/Params.hpp>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

#define NO_LIMIT	INFINITY

Params::Params()
{
	for (int i = 0; i < GUN_COUNT; i++)
		guns[i] = g_guns[i].info;
}

/* The same lines for each gun: guns.pistol.damage, guns.rifle.damage... */
static void	add_gun_fields(std::vector<Params::Field> &fields, t_gun_info *gun)
{
	std::string name = std::string("guns.") + gun->name + ".";

	std::transform(name.begin(), name.end(), name.begin(), ::tolower);
	fields.insert(fields.end(), {
		{name + "magazine",		Params::INT,	&gun->magazine,		"shots before a reload",				1, 100000},
		{name + "reload",		Params::FLOAT,	&gun->reload,		"seconds to reload",					0.01, 60},
		{name + "delay",		Params::FLOAT,	&gun->delay,		"seconds between two shots, smaller is faster", 0.001, 60},
		{name + "automatic",	Params::BOOL,	&gun->automatic,	"shoots as long as the button is held",	0, 0},
		{name + "bullets",		Params::INT,	&gun->bullets,		"bullets in one shot",					1, 64},
		{name + "spread",		Params::FLOAT,	&gun->spread,		"how far from the aim they go, in radians on each side", 0, 3.15},
		{name + "damage",		Params::FLOAT,	&gun->damage,		"of each bullet, see walkers.health",	0, NO_LIMIT},
		{name + "speed",		Params::FLOAT,	&gun->speed,		"of the bullets, blocks per second",	1, 2000},
		{name + "range",		Params::FLOAT,	&gun->range,		"of the bullets, blocks",				0.1, 2000},
		{name + "pierce",		Params::VEC3,	&gun->pierce,		"5 7 50: 50% of the bullets go through 5 to 7 enemies. 0 0 100: stops in the first one", 0, 100},
	});
}

std::vector<Params::Field>	Params::fields()
{
	std::vector<Field> fields = {
		{"world.seed",				LONG,		&world.seed,
			"seed of the terrain and of the entities, 0: a random one",		-NO_LIMIT, NO_LIMIT},
		{"world.render_distance",	INT,		&world.render_distance,
			"chunks loaded around the player, in each direction",				1, 100},
		{"world.stone_percent",		INT,		&world.stone_percent,
			"chance (0-100) that a block of the terrain is stone, 0: empty world", 0, 100},

		{"player.start",			VEC2,		&player.start,
			"where the player starts: x z",										-NO_LIMIT, NO_LIMIT},
		{"player.speed",			FLOAT,		&player.speed,
			"blocks per frame when walking",									0, NO_LIMIT},
		{"player.sprint",			FLOAT,		&player.sprint,
			"how many times faster when sprinting",								0, 1000},
		{"player.collision_radius",	FLOAT,		&player.collision_radius,
			"radius of the player against the blocks",							0, NO_LIMIT},
		{"player.health",			FLOAT,		&player.health,
			"without it the player starts again from player.start",				0.001, NO_LIMIT},
		{"player.heal",				FLOAT,		&player.heal,
			"health per second, when nobody hit it for 3 seconds",				0, NO_LIMIT},
		{"player.collision",		BOOL,		&player.collision,
			"the player is stopped by the blocks",								0, 0},

		{"camera.distance",			FLOAT,		&camera.distance,
			"from the player, in blocks",										0.5, 1000},
		{"camera.pitch",			FLOAT,		&camera.pitch,
			"how much it looks down: 0 the horizon, 89 straight down",			-89, 89},
		{"camera.yaw",				FLOAT,		&camera.yaw,
			"turned around the player, in degrees",								-360, 360},
		{"camera.fov",				FLOAT,		&camera.fov,
			"field of view, in degrees from top to bottom",						10, 120},

		{"walkers.runners",			INT,		&ecs.walker_runners,
			"% of small and fast enemies",										0, 100},
		{"walkers.brutes",			INT,		&ecs.walker_brutes,
			"% of big, slow and strong enemies",								0, 100},
		{"walkers.giants",			INT,		&ecs.walker_giants,
			"% of enemies as wide as two blocks",								0, 100},
		{"walkers.health",			FLOAT,		&ecs.walker_health,
			"of the enemies",													0.001, NO_LIMIT},
		{"walkers.damage",			FLOAT,		&ecs.walker_damage,
			"of a blow to the player, more for the brutes. 0: they do not attack", 0, NO_LIMIT},
		{"walkers.spitters",		INT,		&ecs.spitters,
			"% of enemies that also spit from far",								0, 100},
		{"walkers.spit_damage",		FLOAT,		&ecs.spit_damage,
			"of each spit to the player",										0, NO_LIMIT},
		{"walkers.spit_range",		FLOAT,		&ecs.spit_range,
			"blocks",															0, 200},
		{"walkers.spit_every",		FLOAT,		&ecs.spit_every,
			"seconds between two spits of the same enemy",						0.05, 3600},
		{"walkers.puddle_time",		FLOAT,		&ecs.puddle_time,
			"seconds that a spit stays on the ground. 0: it does not",			0, 3600},
		{"walkers.puddle_damage",	FLOAT,		&ecs.puddle_damage,
			"per second to a player that stands in it",							0, NO_LIMIT},
		{"walkers.burn_time",		FLOAT,		&ecs.burn_time,
			"seconds that they burn after a bomb, and who touches them too. 0: no fire", 0, 3600},
		{"walkers.burn_damage",		FLOAT,		&ecs.burn_damage,
			"of the fire, per second",											0, NO_LIMIT},
		{"walkers.burn_spread",		FLOAT,		&ecs.burn_spread,
			"how many times per second a fire is given to who touches it",		0, NO_LIMIT},
		{"walkers.exploders",		INT,		&ecs.exploders,
			"% of enemies that explode when they die. Their bodies swell and shrink", 0, 100},
		{"walkers.burst_damage",	FLOAT,		&ecs.burst_damage,
			"of this explosion at its center, to the enemies and to the player", 0, NO_LIMIT},
		{"walkers.rise_time",		FLOAT,		&ecs.rise_time,
			"seconds to climb out of the ground when they appear, 0: they are just there",	0, 60},
		{"walkers.stagger_time",	FLOAT,		&ecs.stagger_time,
			"seconds that a bullet or an explosion stops a walker, 0: it only flashes",	0, 10},
		{"walkers.rivals",			INT,		&ecs.rivals,
			"% of enemies in a second camp, in other colors: the two camps fight when they meet", 0, 100},
		{"walkers.rival_damage",	FLOAT,		&ecs.rival_damage,
			"per second to each rival that it touches, more for the brutes",	0, NO_LIMIT},
		{"walkers.hunt_range",		FLOAT,		&ecs.hunt_range,
			"blocks, the rivals go to enemies that are closer than this, 0: they only want the player",	0, HUNT_MOST},
		{"walkers.leapers",			INT,		&ecs.leapers,
			"% of walkers that leap over the others now and then",				0, 100},
		{"walkers.wary",			INT,		&ecs.wary,
			"% of walkers that go around the poison of the bombs",				0, 100},
		{"walkers.healers",			INT,		&ecs.healers,
			"% of walkers in light clothes that give life to the ones of their camp that they touch", 0, 100},
		{"walkers.heal_power",		FLOAT,		&ecs.heal_power,
			"per second, from each healer",				0, NO_LIMIT},
		{"walkers.bodies_time",		FLOAT,		&ecs.bodies_time,
			"seconds that all the dead stay on the ground, with the enemies on the GPU. 0: only the closest ones, see ragdolls", 0, 3600},
		{"walkers.speed",			VEC2,		&ecs.walker_speed,
			"the slowest and the fastest enemy, blocks per second",				0, 100},
		{"walkers.chase",			INT,		&ecs.chase,
			"how they find the player. 0: straight, 1: the shortest way, with a flow field", 0, CHASE_COUNT - 1},
		{"walkers.flow_radius",		INT,		&ecs.flow_radius,
			"of the flow field, blocks. Further, they go straight",				FLOW_MIN_RADIUS, FLOW_MAX_RADIUS},
		{"walkers.flow_far",		INT,		&ecs.flow_far,
			"a bigger field made by another thread, 0: none",					0, FLOW_FAR_RADIUS},

		{"bomb.fuse",				FLOAT,		&ecs.bomb_fuse,
			"seconds before it explodes",										0, 3600},
		{"bomb.radius",				FLOAT,		&ecs.bomb_blast.radius,
			"of the round explosion, blocks",									0.1, 60},
		{"bomb.cross_length",		FLOAT,		&ecs.bomb_blast.length,
			"of each arm of the cross, blocks. 0: no cross",					0, 60},
		{"bomb.cross_width",		FLOAT,		&ecs.bomb_blast.width,
			"of the arms, blocks: 1, 3, 5...",									1, 61},
		{"bomb.damage",				FLOAT,		&ecs.bomb_damage,
			"at its center, less further",										0, NO_LIMIT},
		{"bomb.poison_damage",		FLOAT,		&ecs.poison_damage,
			"of the gas that it leaves, hp per second. 0: no gas",				0, 1000},
		{"bomb.poison_time",		FLOAT,		&ecs.poison_time,
			"seconds before two thirds of the gas are gone",					0.1, 600},
		{"bomb.push",				FLOAT,		&ecs.bomb_push,
			"how strongly it throws the enemies away",							0, 1000},

		{"ragdolls.max",			INT,		&ragdolls.max,
			"bodies of dead enemies at once, 0: none",							0, RAGDOLL_MAX},
		{"ragdolls.seconds",		FLOAT,		&ragdolls.seconds,
			"before a body disappears",											0, 3600},
		{"ragdolls.random",			FLOAT,		&ragdolls.random,
			"how different two deaths are. 0: always the same, 2: wild",		0, 5},

		{"sun.direction",			FLOAT,		&sun.azimuth,
			"where it is around us, in degrees",								-360, 360},
		{"sun.height",				FLOAT,		&sun.elevation,
			"degrees above the horizon, small: long shadows",					SUN_MIN_ELEVATION, 90},
		{"sun.strength",			FLOAT,		&sun.strength,
			"of its light",														0, 100},
		{"sun.color",				VEC3,		&sun.color,
			"red green blue",													0, 1},
		{"sun.ambient",				FLOAT,		&sun.ambient,
			"light of the sky: what the shadows still receive",					0, 100},
		{"sun.sky_color",			VEC3,		&sun.sky_color,
			"color of the light of the sky",									0, 1},
		{"sun.shadows",				BOOL,		&sun.shadows,
			"draw the shadows",													0, 0},
		{"sun.shadow_distance",		FLOAT,		&sun.shadow_distance,
			"no shadow further than this from the camera, 0: no limit",			0, NO_LIMIT},
		{"sun.shadow_map_size",		INT,		&shadow_map_size,
			"sharpness of the shadows in pixels: 4096 takes 256 MB on the GPU, 2048 takes 64 MB", 256, 16384},

		{"look.exposure",			FLOAT,		&look.exposure,
			"brightness of the whole image",									0, 100},
		{"look.contrast",			FLOAT,		&look.contrast,
			"1: unchanged",														0, 10},
		{"look.saturation",			FLOAT,		&look.saturation,
			"0: black and white, 1: unchanged",									0, 10},
		{"look.vignette",			FLOAT,		&look.vignette,
			"darker corners, 0: none",											0, 1},
		{"look.grain",				FLOAT,		&look.grain,
			"noise of a film, 0: none",											0, 1},
		{"look.fog",				FLOAT,		&look.fog_density,
			"0: none, 0.022: half hidden at 38 blocks from the player",			0, 10},
		{"look.fog_color",			VEC3,		&look.fog_color,
			"red green blue",													0, 1},
		{"look.sky",				FLOAT,		&look.sky,
			"brightness of the sky",											0, 100},
		{"look.ground_color",		VEC3,		&look.ground_color,
			"multiplies the color of the dirt, 1 1 1: unchanged",				0, 1},
		{"look.wetness",			FLOAT,		&look.wetness,
			"part of the ground that is damp, 0 to 1",							0, 1},
		{"look.stone_color",		VEC3,		&look.stone_color,
			"multiplies the color of the blocks, 1 1 1: unchanged",				0, 1},
		{"look.bricks",				FLOAT,		&look.bricks,
			"part of the blocks made of bricks, 0 to 1. The others are one stone", 0, 1},
		{"look.relief",				FLOAT,		&look.relief,
			"of the ground and of the stones, 0: flat",							0, 10},

		{"gas.clouds",				INT,		&gas.clouds,
			"clouds in the sky",												0, GAS_MAX_CLOUDS},
		{"gas.cloud_height",		FLOAT,		&gas.cloud_height,
			"blocks above the ground",											0, 10000},
		{"gas.wind",				VEC2,		&gas.wind,
			"blocks per second: x z",											-1000, 1000},

		{"entities.count",			INT,		&entities_count,
			"walkers placed at random around player.start",						0, ENTITIES_LIMIT},
		{"entities.gpu",			BOOL,		&entities_gpu,
			"the GPU moves them, when it can. Not in the headless program",		0, 1},
		{"entities.max",			INT,		&entities_max,
			"walkers at once on the GPU (170 bytes each)",						1, ENTITIES_LIMIT},
		{"entities.radius",			FLOAT,		&entities_radius,
			"they are placed in a disc of this radius (blocks) around player.start", 0, NO_LIMIT},
		{"entity",					VEC2_LIST,	&entities_at,
			"one more walker at x z, the line can be repeated",					-NO_LIMIT, NO_LIMIT},

		{"run.fps",					INT,		&run_fps,
			"frames per second of the headless program and of the tests (the ECS runs at 20)", 1, 1000},
		{"run.vsync",				BOOL,		&run_vsync,
			"the window waits for the screen: no more frames than it can show",	0, 1},
		{"run.seconds",				FLOAT,		&run_seconds,
			"the window closes after this time and prints how long its frames took, 0: never", 0, NO_LIMIT},
		{"run.fight",				INT,		&run_fight,
			"the window fights around the player by itself, to measure it. 1: guns, 2: bombs too", 0, 2},
		{"run.walk",				FLOAT,		&run_walk,
			"the player walks by itself on a circle of this radius, 3 blocks per second, through the blocks. 0: no", 0, 1000},
		{"run.picture",				STRING,		&run_picture,
			"a .ppm file: the last image goes there when run.seconds is over",	0, 0},

		{"objects.player_model",	STRING,		&objects_player_model,
			"what the player looks like: character (animated), or a 3D object like object3d/42.obj", 0, 0},
		{"objects.model_scale",		FLOAT,		&objects_model_scale,
			"scale of the player model",										0, NO_LIMIT},

		{"headless.seconds",		FLOAT,		&headless_seconds,
			"duration of a headless run, 0: until Ctrl+C",						0, NO_LIMIT},
	};

	for (t_gun_info &gun : guns)
		add_gun_fields(fields, &gun);
	return fields;
}

/* ---------------------------------------------------------------- reading */

static std::string	trim(const std::string &text)
{
	const size_t begin = text.find_first_not_of(" \t\r\n");

	if (begin == std::string::npos)
		return "";
	return text.substr(begin, text.find_last_not_of(" \t\r\n") - begin + 1);
}

static bool	parse_long(const std::string &text, long &out)
{
	char	*end;

	errno = 0;
	const long value = std::strtol(text.c_str(), &end, 10);
	if (text.empty() || *end || errno)
		return false;
	out = value;
	return true;
}

static bool	parse_float(const std::string &text, float &out)
{
	char	*end;

	errno = 0;
	const float value = std::strtof(text.c_str(), &end);
	if (text.empty() || *end || errno || !std::isfinite(value))
		return false;
	out = value;
	return true;
}

static bool	parse_bool(std::string text, bool &out)
{
	std::transform(text.begin(), text.end(), text.begin(), ::tolower);
	if (text == "true" || text == "yes" || text == "on" || text == "1")
		out = true;
	else if (text == "false" || text == "no" || text == "off" || text == "0")
		out = false;
	else
		return false;
	return true;
}

/* count numbers, separated by spaces or commas */
static bool	parse_numbers(std::string text, float *out, int count)
{
	std::replace(text.begin(), text.end(), ',', ' ');
	std::istringstream	in(text);
	std::string			word;
	float				values[4];

	for (int i = 0; i < count; i++)
		if (!(in >> word) || !parse_float(word, values[i]))
			return false;
	if (in >> word)
		return false;
	std::copy(values, values + count, out);
	return true;
}

static std::string	unquote(const std::string &text)
{
	if (text.size() >= 2 && text.front() == '"' && text.back() == '"')
		return text.substr(1, text.size() - 2);
	return text;
}

static const char	*type_name(Params::e_type type)
{
	switch (type)
	{
		case Params::INT:		return "a whole number";
		case Params::LONG:		return "a whole number";
		case Params::FLOAT:		return "a number";
		case Params::BOOL:		return "true or false";
		case Params::STRING:	return "a text";
		case Params::VEC2:		return "two numbers: x z";
		case Params::VEC2_LIST:	return "two numbers: x z";
		case Params::VEC3:		return "three numbers";
	}
	return "?";
}

static bool	in_limits(double value, const Params::Field &field, std::string &error)
{
	if (value >= field.min && value <= field.max)
		return true;
	std::ostringstream message;
	message << field.key << " must be between " << field.min << " and " << field.max
		<< ", not " << value;
	error = message.str();
	return false;
}

bool	Params::set(const std::string &key, const std::string &value, std::string &error)
{
	error.clear();
	for (const Field &field : fields())
	{
		if (key != field.key)
			continue;

		bool		ok = false;
		long		whole;
		float		number;
		glm::vec2	position;
		glm::vec3	numbers;

		switch (field.type)
		{
			case INT:
				ok = parse_long(value, whole) && whole >= INT_MIN && whole <= INT_MAX;
				if (ok && (ok = in_limits(whole, field, error)))
					*(int *)field.value = (int)whole;
				break;
			case LONG:
				ok = parse_long(value, whole);
				if (ok && (ok = in_limits(whole, field, error)))
					*(long *)field.value = whole;
				break;
			case FLOAT:
				ok = parse_float(value, number);
				if (ok && (ok = in_limits(number, field, error)))
					*(float *)field.value = number;
				break;
			case BOOL:
				ok = parse_bool(value, *(bool *)field.value);
				break;
			case STRING:
				*(std::string *)field.value = unquote(value);
				ok = true;
				break;
			case VEC2:
				ok = parse_numbers(value, &position.x, 2);
				if (ok && (ok = in_limits(position.x, field, error) && in_limits(position.y, field, error)))
					*(glm::vec2 *)field.value = position;
				break;
			case VEC3:
				ok = parse_numbers(value, &numbers.x, 3);
				if (ok && (ok = in_limits(numbers.x, field, error) && in_limits(numbers.y, field, error)
					&& in_limits(numbers.z, field, error)))
					*(glm::vec3 *)field.value = numbers;
				break;
			case VEC2_LIST:
				ok = parse_numbers(value, &position.x, 2);
				if (ok)
					((std::vector<glm::vec2> *)field.value)->push_back(position);
				break;
		}
		if (!ok && error.empty())
			error = "bad value '" + value + "' for " + key + ": expected " + type_name(field.type);
		return ok;
	}
	error = "unknown parameter '" + key + "'";
	return false;
}

bool	Params::loadText(const std::string &text, std::string &error, const std::string &origin)
{
	std::istringstream	in(text);
	std::string			line;

	for (int number = 1; std::getline(in, line); number++)
	{
		/* a comment starts the line or follows a space, so a # inside a path is kept */
		for (size_t i = 0; i < line.size(); i++)
		{
			if (line[i] == '#' && (i == 0 || line[i - 1] == ' ' || line[i - 1] == '\t'))
			{
				line.erase(i);
				break;
			}
		}
		line = trim(line);
		if (line.empty())
			continue;

		const size_t equal = line.find('=');
		std::string message;
		if (equal == std::string::npos)
			message = "expected key = value";
		else
			set(trim(line.substr(0, equal)), trim(line.substr(equal + 1)), message);
		if (!message.empty())
		{
			error = origin + ":" + std::to_string(number) + ": " + message;
			return false;
		}
	}
	return true;
}

bool	Params::loadFile(const std::string &path, std::string &error)
{
	std::ifstream		file(path);
	std::ostringstream	text;

	if (!file.is_open())
	{
		error = path + ": cannot open the file";
		return false;
	}
	text << file.rdbuf();
	return loadText(text.str(), error, path);
}

/* ---------------------------------------------------------------- writing */

void	Params::write(std::ostream &out, bool commented) const
{
	const char *comment = commented ? "# " : "";

	for (const Field &field : const_cast<Params *>(this)->fields())
	{
		out << "# " << field.help << '\n';
		switch (field.type)
		{
			case INT:		out << comment << field.key << " = " << *(int *)field.value; break;
			case LONG:		out << comment << field.key << " = " << *(long *)field.value; break;
			case FLOAT:		out << comment << field.key << " = " << *(float *)field.value; break;
			case BOOL:		out << comment << field.key << " = " << (*(bool *)field.value ? "true" : "false"); break;
			case STRING:	out << comment << field.key << " = " << *(std::string *)field.value; break;
			case VEC2:
			{
				const glm::vec2 &value = *(glm::vec2 *)field.value;
				out << comment << field.key << " = " << value.x << ' ' << value.y;
				break;
			}
			case VEC3:
			{
				const glm::vec3 &value = *(glm::vec3 *)field.value;
				out << comment << field.key << " = " << value.r << ' ' << value.g << ' ' << value.b;
				break;
			}
			case VEC2_LIST:
			{
				const std::vector<glm::vec2> &list = *(std::vector<glm::vec2> *)field.value;
				if (list.empty())
					out << "# " << field.key << " = x z";
				for (size_t i = 0; i < list.size(); i++)
					out << (i ? "\n" : "") << comment << field.key << " = " << list[i].x << ' ' << list[i].y;
				break;
			}
		}
		out << "\n\n";
	}
}

/* ---------------------------------------------------------------- programs */

bool	Params::fromCommandLine(int ac, char **av, Params &params,
			std::vector<std::string> &rest, int &exit_code)
{
	std::string	path;
	bool		required = false;
	bool		dump = false;
	std::string	error;

	exit_code = 0;
	for (int i = 1; i < ac; i++)
	{
		const std::string arg = av[i];
		if (arg == "--params")
		{
			if (i + 1 >= ac)
			{
				std::cerr << "params: --params needs a file" << std::endl;
				exit_code = 2;
				return false;
			}
			path = av[++i];
			required = true;
		}
		else if (arg == "--dump-params")
			dump = true;
		else
			rest.push_back(arg);
	}

	if (!required)
	{
		std::ifstream file(PARAMS_DEFAULT_FILE);
		if (file.is_open())
			path = PARAMS_DEFAULT_FILE;
	}
	if (!path.empty())
	{
		if (!params.loadFile(path, error))
		{
			std::cerr << "params: " << error << std::endl;
			exit_code = 2;
			return false;
		}
		std::cerr << "params: loaded " << path << std::endl;
	}
	if (dump)
	{
		params.write(std::cout);
		return false;
	}
	return true;
}

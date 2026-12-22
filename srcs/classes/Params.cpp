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

std::vector<Params::Field>	Params::fields()
{
	return {
		{"world.seed",				LONG,		&world_seed,
			"seed of the terrain and of the entities, 0: a random one",		-NO_LIMIT, NO_LIMIT},
		{"world.render_distance",	INT,		&world_render_distance,
			"chunks loaded around the player, in each direction",				1, 100},
		{"world.stone_percent",		INT,		&world_stone_percent,
			"chance (0-100) that a block of the terrain is stone, 0: empty world", 0, 100},

		{"player.start",			VEC2,		&player_start,
			"where the player starts: x z",										-NO_LIMIT, NO_LIMIT},
		{"player.speed",			FLOAT,		&player_speed,
			"blocks per frame when walking (x20 when sprinting)",				0, NO_LIMIT},
		{"player.collision_radius",	FLOAT,		&player_collision_radius,
			"radius of the player against the blocks",							0, NO_LIMIT},
		{"player.collision",		BOOL,		&player_collision,
			"the player is stopped by the blocks",								0, 0},

		{"entities.count",			INT,		&entities_count,
			"entities placed at random around player.start",					0, 1000000},
		{"entities.spread",			FLOAT,		&entities_spread,
			"they are placed in a square of +- spread blocks around player.start", 0, NO_LIMIT},
		{"entity",					VEC2_LIST,	&entities_at,
			"one more entity at x z, the line can be repeated",					-NO_LIMIT, NO_LIMIT},

		{"ecs.ticks_per_second",	INT,		&ecs_ticks_per_second,
			"ECS cycles per second",											1, 1000},
		{"run.fps",					INT,		&run_fps,
			"frames per second of the headless program and of the tests",		1, 1000},

		{"objects.player_model",	STRING,		&objects_player_model,
			"3D object (.obj) drawn for the player",							0, 0},
		{"objects.entity_model",	STRING,		&objects_entity_model,
			"3D object (.obj) drawn for the entities",							0, 0},
		{"objects.model_scale",		FLOAT,		&objects_model_scale,
			"scale of the player model",										0, NO_LIMIT},

		{"headless.seconds",		FLOAT,		&headless_seconds,
			"duration of a headless run, 0: until Ctrl+C",						0, NO_LIMIT},
	};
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

/* "x z" or "x, z" */
static bool	parse_vec2(std::string text, glm::vec2 &out)
{
	std::replace(text.begin(), text.end(), ',', ' ');
	std::istringstream	in(text);
	std::string			x, z, more;

	if (!(in >> x >> z) || (in >> more))
		return false;
	glm::vec2 value;
	if (!parse_float(x, value.x) || !parse_float(z, value.y))
		return false;
	out = value;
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
				ok = parse_vec2(value, *(glm::vec2 *)field.value);
				break;
			case VEC2_LIST:
				ok = parse_vec2(value, position);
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

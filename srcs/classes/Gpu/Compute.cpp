#include <classes/Gpu/Compute.hpp>

#include <cstdio>
#include <fstream>
#include <sstream>

static bool	read_file(const std::string &path, std::string *text)
{
	std::ifstream		file(path);
	std::stringstream	stream;

	if (!file)
	{
		fprintf(stderr, "%s: not found. Run it from the root of the repository\n", path.c_str());
		return false;
	}
	stream << file.rdbuf();
	*text = stream.str();
	return true;
}

GLuint	load_compute(const std::string &common, const std::string &file, const std::string &defines)
{
	std::string	shared, own;
	GLint		ok = 0;
	char		log[4096] = "";

	if (!read_file(common, &shared) || !read_file(file, &own))
		return 0;
	/* #line: the errors give the line of the file, not of the sum of the texts */
	const std::string	text = "#version 450 core\n" + defines + shared + "\n#line 1\n" + own;
	const char			*source = text.c_str();
	const GLuint		shader = glCreateShader(GL_COMPUTE_SHADER);
	const GLuint		program = glCreateProgram();

	glShaderSource(shader, 1, &source, NULL);
	glCompileShader(shader);
	glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
	if (!ok)
		glGetShaderInfoLog(shader, sizeof(log), NULL, log);
	else
	{
		glAttachShader(program, shader);
		glLinkProgram(program);
		glGetProgramiv(program, GL_LINK_STATUS, &ok);
		glGetProgramInfoLog(program, sizeof(log), NULL, log);
	}
	glDeleteShader(shader);
	if (ok)
		return program;
	fprintf(stderr, "%s:\n%s\n", file.c_str(), log);
	glDeleteProgram(program);
	return 0;
}

#ifndef GPU_COMPUTE_HPP
#define GPU_COMPUTE_HPP

#include <string>
#include <glad/glad.h>

/*
A program made from one compute shader: `common`, then `file`, after these #define.
0 when it does not work, and says why.
*/
GLuint	load_compute(const std::string &common, const std::string &file, const std::string &defines = "");

#endif

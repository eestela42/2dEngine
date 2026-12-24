/* The shaders of the display: only the game uses them, so without this test only the window knows that one is broken */
#include "gpu.hpp"

#include <classes/ShaderHandler.hpp>

/* As the game when it starts. One that does not compile, or two that do not go together, stop the program: the log says why */
TEST(gpu_shaders_of_the_display)
{
	t_scene			scene;

	scene_make(&scene, glm::vec2(0), 10);
	scene_start(&scene);						// opens OpenGL
	ShaderHandler	shaders("shaders");

	for (const char *name : {"entity", "impostor", "impostor_bake", "player", "ragdoll"})
		CHECK(shaders.GetShader(name) != NULL);
	CHECK_EQ(glGetError(), (GLenum)GL_NO_ERROR);
}

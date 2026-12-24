#ifndef SKYBOX_HPP
# define SKYBOX_HPP

#include <iostream>
#include <vector>
#include <cmath>
#include <glm/glm.hpp>
# include <stdio.h>
#include <string>
#include <fstream>
#include <sstream>
#include <iostream>


#include <string>
#include <stb/stb_image.h>
#include <classes/Shader.hpp>
# include <filesystem>


class SkyBox
{
	public:
		SkyBox(Shader *skyBoxShader);
		~SkyBox();


		void drawSkybox(glm::mat4 view, glm::mat4 proj, glm::vec3 pos);

		
		
		Shader *shader;


		unsigned int skyboxVAO, skyboxVBO;
		unsigned int cubemapTexture;
		

	private:
};







#endif
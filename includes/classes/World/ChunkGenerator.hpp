#ifndef CHUNKGENERATOR_HPP
# define CHUNKGENERATOR_HPP

#include <iostream>
#include <stdlib.h>
#include <vector>
#include <cmath>
#include <glm/glm.hpp>
# include <math.h>
# include <chrono>
#include <cmath>
#include <random>
#include <algorithm>
#include <numeric>

#include <classes/World/PerlinNoise.hpp>
#include <classes/World/ChunkClassic.hpp>


class ChunkGenerator
{
	private :

	public :
	
	std::vector<PerlinNoise*> 		noiseList;


	u_char *data;
	
	int posX;
	int posY;
	u_int sizeX;
	u_int sizeY;
	u_int sizeZ;

	int ground_height;
	int hill_height;
	double p_x;
	double p_y;

	int seed = 0;


	std::default_random_engine engine;

		~ChunkGenerator();
		ChunkGenerator();
		/* it owns its noises */
		ChunkGenerator(const ChunkGenerator &) = delete;
		ChunkGenerator &operator=(const ChunkGenerator &) = delete;
		
		/* Take a new seed, and make the noises again from it */
		void initNoise(u_int seed);

		u_char*		generator(glm::ivec2 tmp_pos);

		void		generateTree(int x, int y, int z);
		int 		genBedrock(u_char *data, int x, int y);

		
		int			genUnderLayer(int pos, int &z);
		int			genOverLayer( int pos, int &z);

		int 		gen2DCave(int hill_height, int pos, int &z);

		int 		genWater(int pos, int &z);
		int 		gen3DCave(int hill_height, int pos, int &z);
};

#endif
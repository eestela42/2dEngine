#ifndef CHUNKINSTANCIATOR_HPP
# define CHUNKINSTANCIATOR_HPP

#include <classes/World/ChunkClassic.hpp>
#include <classes/World/ChunkRLE.hpp>
#include <classes/World/Chunk2D.hpp>
#include <glm/glm.hpp>
#include <deque>
#include <memory>

#include <classes/World/ChunkGenerator.hpp>



class ChunkInstanciator
{
	private :

	ChunkGenerator 						generator;


	std::vector<std::vector<AChunk*>> 	tabChunks;
	std::mutex 							tabChunks_mutex;

	glm::ivec2 							position;

	int 								renderDistance;
	int 								generationDistance;
	int 								size_tab;

	
	std::mutex 							&realPlayerPos_mutex;
	glm::vec3 							&realPlayerPos;


	std::mutex 							&to_VAO_mutex;
	std::deque<info_VAO*> 				&to_VAO;

	std::mutex 							&toDeleteVAO_mutex;
	std::deque<vao_delete_operation> 	&toDeleteVAO;
	std::uint64_t						vaoOperationSequence = 0;

	std::mutex 							&endThread_mutex;
	bool 								&endThread;

	std::mutex							_keepUpdating_mutex;
	bool								_keepupdating = true;
	bool								&casse_block;


	std::mutex							_updateMutex;
	int 								&displayDistance;



	
	
	void 								deleteBadChunk(glm::ivec2 chunkTabPos);
	glm::ivec2							getPlayerChunkPos();
	void 								createGoodChunk(glm::ivec2 chunkPos, glm::ivec2 chunkTabPos, glm::ivec2 playerChunkPos);
	void 								updateChunk(glm::ivec2 chunkWorldPos, glm::ivec2 chunkTabPos, glm::ivec2 playerChunkPos);
	void 								checkChunkPosTab(glm::ivec2 chunkWorldPos, glm::ivec2 chunkTabPos, glm::ivec2 playerChunkPos, int x, int y);



	bool 								compileChunksWithNeighbours(AChunk *chunk, s_neighbours neighbours);
		
	
	s_neighbours 						getNeighbours(glm::ivec2 tabPos, glm::ivec2 chunkPos);
	
	void 								setChunkNeighbours(AChunk *chunk, s_neighbours neighbours);

	//PARKOUR

	glm::ivec2 incr[4] = {glm::ivec2(1, 0), glm::ivec2(0, 1), glm::ivec2(-1, 0), glm::ivec2(0, -1)};
	u_int incr_pos = 0;


	u_int size_pos = 0;
	u_int size_direction = 0;

	int getNextPos(glm::ivec2 &pos);
	void resetGetNextPos();

	/*
	What the terrain is made from, given to each new chunk.
	The chunk thread reads them: change them only with _updateMutex locked.
	*/
	long int _currentSeed;
	const int _stonePercent;

	public :

	/* stonePercent: chance (0-100) that a block of the terrain is stone */
	ChunkInstanciator(u_int renderDistance, int stonePercent,
						glm::vec3 &playerPos, std::mutex &playerPos_mutex,
						// std::deque<vao_operation> &vaoAddOperations,
						// std::deque<vao_operation> &vaoRemoveOperations,
						// std::uint64_t &vaoOperationSequence,
						// std::mutex &vaoOperations_mutex,
						std::deque<info_VAO*> &to_VAO,
						std::mutex &to_VAO_mutex,
						std::deque<vao_delete_operation> &toDeleteVAO,
						std::mutex &toDeleteVAO_mutex,
						bool &windoeShouldClose, std::mutex &windowShouldClose_mutex,
						bool& casse_block,
						int &displayDistance);

	~ChunkInstanciator();

	std::mutex 							&getTabChunks_mutex();
	std::vector<std::vector<AChunk*>> 	&getTabChunks();

	
	void update();

	void deleteAllChunks();
	
	long int getCurrentSeed() const;

	void unloadAllChunks();

	void changeSeed(long int seed);
	
	void changeRenderDistance(int newRenderDistance);
	
	void setKeepUpdating(bool status);
	
	bool getKeepUpdating();
};



#endif
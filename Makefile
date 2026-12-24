################################################################################
#                               Filename output                                #
################################################################################

NAME		=	ft_miencraft

################################################################################
#                               Sources filenames                              #
################################################################################

CPP_FILES = $(shell find $(SRCS_DIR) -name '*.cpp')
C_FILES = $(shell find $(SRCS_DIR) -name '*.c')



################################################################################
#                         Sources and objects directories                      #
################################################################################

SRCS_DIR = srcs
OBJS_DIR = objects-dependances
DEPS_DIR = $(OBJS_DIR)


################################################################################
#                                      ImGUI                                   #
################################################################################

IMGUI_DIR = imgui
IMGUI_BACKENDS = $(IMGUI_DIR)/backends

IMGUI_FILES = \
	$(IMGUI_DIR)/imgui.cpp \
	$(IMGUI_DIR)/imgui_draw.cpp \
	$(IMGUI_DIR)/imgui_tables.cpp \
	$(IMGUI_DIR)/imgui_widgets.cpp \
	$(IMGUI_DIR)/imgui_demo.cpp \
	$(IMGUI_BACKENDS)/imgui_impl_glfw.cpp \
	$(IMGUI_BACKENDS)/imgui_impl_opengl3.cpp

################################################################################
#                              Commands and arguments                          #
################################################################################

CC	   =	g++ 
# make re OPT=-O0 to follow the code step by step in a debugger
OPT = -O2
CFLAGS = -std=c++17 -g3 -Iincludes -I$(IMGUI_DIR) -I$(IMGUI_BACKENDS) -MMD -MP
OPENGL = -lglfw -lGL -lX11 -llmdb
RM			=	rm -rf

################################################################################
#                                 Defining colors                              #
################################################################################

_RED		=	\033[31m
_GREEN		=	\033[32m
_YELLOW		=	\033[33m
_CYAN		=	\033[96m
_NC			=	\033[0m

################################################################################
#                                    Objects                                    #
################################################################################

CPP_OBJS = $(patsubst $(SRCS_DIR)/%.cpp,$(OBJS_DIR)/%.o,$(CPP_FILES))
C_OBJS = $(patsubst $(SRCS_DIR)/%.c,$(OBJS_DIR)/%.o,$(C_FILES))

$(shell mkdir -p $(sort $(dir $(CPP_OBJS))) $(sort $(dir $(C_OBJS))))

$(OBJS_DIR)/%.o: $(SRCS_DIR)/%.c
	@ echo "\t$(_YELLOW) compiling... $*.c$(_NC)"
	@$(CC) $(CFLAGS) $(OPT) -c $< -o $@

$(OBJS_DIR)/%.o: $(SRCS_DIR)/%.cpp
	@ echo "\t$(_YELLOW) compiling... $*.cpp$(_NC)"
	@$(CC) $(CFLAGS) $(OPT) -c $< -o $@

################################################################################
#                                  Dependances                                 #
################################################################################

CPP_DEPS = $(patsubst $(OBJS_DIR)/%.o,$(DEPS_DIR)/%.d,$(CPP_OBJS))
C_DEPS = $(patsubst $(OBJS_DIR)/%.o,$(DEPS_DIR)/%.d,$(C_OBJS))
DEP_FILES = $(CPP_DEPS) $(C_DEPS)

$(shell mkdir -p $(sort $(dir $(DEP_FILES))))

$(DEPS_DIR)/%.d: $(SRCS_DIR)/%.cpp | $(DEPS_DIR)
	@ echo "\t$(_YELLOW) compiling... $*.d$(_NC)"
	@$(CC) $(CFLAGS) -MM $< -MT $(@:.d=.o) -MF $@

$(DEPS_DIR)/%.d: $(SRCS_DIR)/%.c | $(DEPS_DIR)
	@ echo "\t$(_YELLOW) compiling... $*.d$(_NC)"
	@$(CC) $(CFLAGS) -MM $< -MT $(@:.d=.o) -MF $@

################################################################################
#                                   Command                                    #
################################################################################

all: init $(NAME)

init:
	@ if test -f $(NAME);\
		then echo "$(_CYAN)[program already created]$(_NC)";\
		else \
		echo "$(_YELLOW)[Initialize program]$(_NC)";\
		$(shell mkdir -p $(sort $(dir $(CPP_OBJS))) $(sort $(dir $(C_OBJS)))) \
	fi

$(NAME): $(CPP_OBJS) $(C_OBJS)
	@ echo "\t$(_YELLOW)[Creating program]$(_NC)"
	@$(CC) $(CFLAGS) $(CPP_OBJS) $(C_OBJS) $(IMGUI_FILES) $(OPENGL) -I$(IMGUI_DIR) -I$(IMGUI_BACKENDS) -Llibs -o $(NAME) -ldl -lpthread
	@ echo "$(_GREEN)[program created & ready]$(_NC)"

clean:
	echo "$(_RED)[cleaning up .out & objects files]"
	@$(RM) $(OBJS_DIR)
	@$(RM) $(DEPS_DIR)

fclean: clean
	@ echo "$(_RED)[cleaning up .out, objects & library files]$(_NC)"
	@$(RM) $(NAME) $(HEADLESS_BASE) $(HEADLESS_BASE)-* $(TEST_BASE) $(TEST_BASE)-* $(GPU_TEST_NAME) $(BENCH_NAME) $(CHASE_BENCH_NAME) $(STRESS_BENCH_NAME) $(GPU_BENCH_NAME) $(DRAW_BENCH_NAME)

re: fclean all

################################################################################
#                                   Headless                                   #
################################################################################

# A second program with no window and no graphics API: no GLFW, OpenGL, X11, ImGui or glad.
# World generation, chunk compilation and the ECS run in their real threads.
# What happens is written in headless/<date>_<time>/, headless/latest is the last run.
#
#   make headless                 build ./ft_miencraft_headless
#   make headless-run             build and run it (headless.seconds of the parameters, 10 by default)
#        TIME=30                  for 30 seconds (TIME=0: until Ctrl+C)
#        PARAMS=file.conf         with these parameters (else params.conf when it exists)
#   SAN=address or SAN=thread     build it apart with that sanitizer (./ft_miencraft_headless-address ...)
#
#   make test                     build and run every test of tests/ (see tests/README.md)
#        T=entities               only the tests whose name contains "entities"
#   make test-gpu                 the crowd on the GPU, needs a card (docs/gpu-tests.md)
#   make bench                    how long an ECS tick takes, in the real world
#   make bench-chase              straight or flow field: which way to chase the player is the best
#   make params-example           write params.example.conf: every parameter, with its default

TIME =
PARAMS =
T =
SAN =

HEADLESS_BASE		:= $(NAME)_headless
HEADLESS_NAME		:= $(HEADLESS_BASE)
HEADLESS_OBJS_DIR	:= $(OBJS_DIR)/headless
HEADLESS_FLAGS		:= -std=c++17 -g3 $(OPT) -Iincludes -MMD -MP -DHEADLESS
HEADLESS_LIBS		:= -Llibs -llmdb -lpthread

TEST_BASE			:= run_tests
TEST_NAME			:= $(TEST_BASE)

ifneq ($(SAN),)
TEST_NAME			:= $(TEST_BASE)-$(SAN)
HEADLESS_NAME		:= $(HEADLESS_BASE)-$(SAN)
HEADLESS_OBJS_DIR	:= $(OBJS_DIR)/headless-$(SAN)
HEADLESS_FLAGS		+= -O1 -fsanitize=$(SAN) -fno-omit-frame-pointer
endif

# Everything except what draws or opens the window. A new file that uses OpenGL, GLFW or ImGui goes in this list
GRAPHICS_SRCS		:= $(addprefix $(SRCS_DIR)/, stb_image.cpp $(addprefix classes/, Shader.cpp ShaderHandler.cpp Window.cpp \
						$(addprefix Game/, Game.cpp InputHandler.cpp SkyBox.cpp mesh.cpp \
						EntityRenderer.cpp CrowdRenderer.cpp Impostors.cpp GasRenderer.cpp LookRenderer.cpp ShadowMap.cpp))) \
						$(shell find $(SRCS_DIR)/classes/Texture $(SRCS_DIR)/classes/VAO $(SRCS_DIR)/classes/Gpu -name '*.cpp')
HEADLESS_SRCS		:= $(filter-out $(GRAPHICS_SRCS), $(shell find $(SRCS_DIR) -name '*.cpp'))
HEADLESS_OBJS		:= $(patsubst $(SRCS_DIR)/%.cpp,$(HEADLESS_OBJS_DIR)/%.o,$(HEADLESS_SRCS))

$(HEADLESS_OBJS_DIR)/%.o: $(SRCS_DIR)/%.cpp
	@mkdir -p $(dir $@)
	@ echo "\t$(_YELLOW) compiling (headless)... $*.cpp$(_NC)"
	@$(CC) $(HEADLESS_FLAGS) -c $< -o $@

$(HEADLESS_NAME): $(HEADLESS_OBJS)
	@ echo "\t$(_YELLOW)[Creating headless program]$(_NC)"
	@$(CC) $(HEADLESS_FLAGS) $(HEADLESS_OBJS) $(HEADLESS_LIBS) -o $(HEADLESS_NAME)
	@ echo "$(_GREEN)[$(HEADLESS_NAME) created & ready]$(_NC)"

headless: $(HEADLESS_NAME)

headless-run: $(HEADLESS_NAME)
	@./$(HEADLESS_NAME) $(TIME) $(if $(PARAMS),--params $(PARAMS))

params-example: $(HEADLESS_NAME)
	@./$(HEADLESS_NAME) --params /dev/null --dump-params | sed 's/^\([a-z]\)/# \1/' > params.example.conf
	@ echo "$(_GREEN)[params.example.conf written]$(_NC)"

################################################################################
#                                     Tests                                    #
################################################################################

# The tests are built on the headless objects (no graphics), plus every .cpp of tests/.

# tests/gpu/ needs OpenGL: it is another program, make test-gpu
TEST_SRCS			:= $(shell find tests -name '*.cpp' -not -path 'tests/gpu/*')
TEST_OBJS			:= $(patsubst %.cpp,$(HEADLESS_OBJS_DIR)/%.o,$(TEST_SRCS))
TEST_ENGINE_OBJS	:= $(filter-out $(HEADLESS_OBJS_DIR)/main.o,$(HEADLESS_OBJS))

$(HEADLESS_OBJS_DIR)/tests/%.o: tests/%.cpp
	@mkdir -p $(dir $@)
	@ echo "\t$(_YELLOW) compiling (tests)... $*.cpp$(_NC)"
	@$(CC) $(HEADLESS_FLAGS) -Itests -c $< -o $@

$(TEST_NAME): $(TEST_ENGINE_OBJS) $(TEST_OBJS)
	@$(CC) $(HEADLESS_FLAGS) $(TEST_ENGINE_OBJS) $(TEST_OBJS) $(HEADLESS_LIBS) -o $(TEST_NAME)

test: $(TEST_NAME)
	@./$(TEST_NAME) $(T)

# The crowd on the GPU next to the one of the CPU, without a window (EGL). See docs/gpu-tests.md
#	make test-gpu T=clear			only the tests whose name contains "clear"
#	make test-gpu GPU=AMD			on another card
# No such card: it says so, and nothing fails. It has its own objects, with room for a million entities
GPU_TEST_NAME		:= run_tests_gpu
GPU_TEST_DIR		:= $(OBJS_DIR)/test-gpu
GPU_TEST_SRCS		:= $(wildcard tests/gpu/*.cpp tests/framework/*.cpp $(SRCS_DIR)/classes/Gpu/*.cpp) bench/gpu/Context.cpp \
						$(filter-out %/Terrain.cpp,$(shell find $(SRCS_DIR)/classes/ECS -name '*.cpp')) \
						$(addprefix $(SRCS_DIR)/classes/, Params.cpp Shader.cpp ShaderHandler.cpp Game/GunList.cpp Game/Parts.cpp)
GPU_TEST_OBJS		:= $(patsubst %.cpp,$(GPU_TEST_DIR)/%.o,$(GPU_TEST_SRCS)) $(GPU_TEST_DIR)/glad.o
GPU = NVIDIA

$(GPU_TEST_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	@$(CC) -std=c++17 -g3 $(OPT) -Iincludes -Itests -Ibench/gpu -MMD -MP -DHEADLESS -DECS_MAX_ENTITIES=1048576 -c $< -o $@

$(GPU_TEST_DIR)/glad.o: $(SRCS_DIR)/glad.c
	@mkdir -p $(dir $@)
	@$(CC) -g3 $(OPT) -Iincludes -c $< -o $@

$(GPU_TEST_NAME): $(GPU_TEST_OBJS)
	@$(CC) $(GPU_TEST_OBJS) -lEGL -ldl -lpthread -o $(GPU_TEST_NAME)

test-gpu: $(GPU_TEST_NAME)
	@TEST_GPU=$(GPU) ./$(GPU_TEST_NAME) $(T)

################################################################################
#                                   Benchmark                                  #
################################################################################

BENCH_NAME			:= run_bench

$(BENCH_NAME): $(TEST_ENGINE_OBJS) bench/ecs_bench.cpp
	@$(CC) $(HEADLESS_FLAGS) -MF $(HEADLESS_OBJS_DIR)/bench.d $(TEST_ENGINE_OBJS) bench/ecs_bench.cpp $(HEADLESS_LIBS) -o $(BENCH_NAME)

bench: $(BENCH_NAME)
	@./$(BENCH_NAME)

# The ECS alone, with room for many more entities than the game: it needs its own objects
CHASE_BENCH_NAME	:= run_bench_chase
CHASE_BENCH_SRCS	:= bench/chase_bench.cpp $(filter-out %/Terrain.cpp,$(shell find $(SRCS_DIR)/classes/ECS -name '*.cpp'))

$(CHASE_BENCH_NAME): $(CHASE_BENCH_SRCS) $(wildcard includes/classes/ECS/*.hpp)
	@$(CC) -std=c++17 $(OPT) -Iincludes -DHEADLESS -DECS_MAX_ENTITIES=65536 $(CHASE_BENCH_SRCS) -lpthread -o $(CHASE_BENCH_NAME)

bench-chase: $(CHASE_BENCH_NAME)
	@./$(CHASE_BENCH_NAME)

# Everything at once, up to a million walkers: does it stay above 100 ticks per second ?
#	make bench-stress N="100000 1000000"		only these numbers
STRESS_BENCH_NAME	:= run_bench_stress
STRESS_BENCH_SRCS	:= bench/stress_bench.cpp $(filter-out %/Terrain.cpp,$(shell find $(SRCS_DIR)/classes/ECS -name '*.cpp'))
N =

$(STRESS_BENCH_NAME): $(STRESS_BENCH_SRCS) $(wildcard includes/classes/ECS/*.hpp)
	@$(CC) -std=c++17 -g3 $(OPT) -Iincludes -DHEADLESS -DECS_MAX_ENTITIES=1048576 $(STRESS_BENCH_SRCS) -lpthread -o $(STRESS_BENCH_NAME)

bench-stress: $(STRESS_BENCH_NAME)
	@./$(STRESS_BENCH_NAME) $(N)

# The same war in compute shaders, without a window (EGL). See docs/gpu.md
#	make bench-gpu ARGS="--gpu AMD 65536"
#	make bench-gpu ARGS=check					compare it with the ECS of the CPU
GPU_BENCH_NAME		:= run_bench_gpu
GPU_BENCH_SRCS		:= $(wildcard bench/gpu/*.cpp $(SRCS_DIR)/classes/Gpu/*.cpp) $(filter-out %/Terrain.cpp,$(shell find $(SRCS_DIR)/classes/ECS -name '*.cpp'))
ARGS =

$(GPU_BENCH_NAME): $(GPU_BENCH_SRCS) $(wildcard bench/gpu/*.hpp includes/classes/Gpu/*.hpp) $(wildcard includes/classes/ECS/*.hpp)
	@$(CC) -x c -g3 $(OPT) -Iincludes -c $(SRCS_DIR)/glad.c -o $(OBJS_DIR)/glad_gpu_bench.o
	@$(CC) -std=c++17 -g3 $(OPT) -Iincludes -DHEADLESS -DECS_MAX_ENTITIES=1048576 $(GPU_BENCH_SRCS) \
		$(OBJS_DIR)/glad_gpu_bench.o -lEGL -ldl -lpthread -o $(GPU_BENCH_NAME)

bench-gpu: $(GPU_BENCH_NAME)
	@./$(GPU_BENCH_NAME) $(ARGS)

# How long it takes to draw a crowd, in a texture: no window is opened. See docs/draw-crowd.md
#	make bench-draw ARGS="--gpu AMD 100000"		on this card, only this number of walkers
# It has its own objects, with room for a million entities
DRAW_BENCH_NAME		:= run_bench_draw
DRAW_BENCH_DIR		:= $(OBJS_DIR)/bench-draw
DRAW_BENCH_SRCS		:= $(wildcard bench/draw/*.cpp) $(addprefix $(SRCS_DIR)/, stb_image.cpp classes/Shader.cpp \
						classes/ShaderHandler.cpp classes/Frustum.cpp classes/ECS/Workers.cpp classes/ECS/Tiles.cpp \
						classes/ECS/Blast.cpp \
						$(addprefix classes/Game/, Camera.cpp EntityRenderer.cpp CrowdRenderer.cpp CrowdPoses.cpp Impostors.cpp LookRenderer.cpp ShadowMap.cpp Sun.cpp \
						Surface.cpp Parts.cpp EntityModels.cpp PlayerModel.cpp GunList.cpp Ragdoll.cpp Skeleton.cpp \
						PlayerAnimation.cpp Guns.cpp))
DRAW_BENCH_OBJS		:= $(patsubst %.cpp,$(DRAW_BENCH_DIR)/%.o,$(DRAW_BENCH_SRCS)) $(DRAW_BENCH_DIR)/glad.o

$(DRAW_BENCH_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	@$(CC) -std=c++17 -g3 $(OPT) -Iincludes -MMD -MP -DHEADLESS -DECS_MAX_ENTITIES=1048576 -c $< -o $@

$(DRAW_BENCH_DIR)/glad.o: $(SRCS_DIR)/glad.c
	@mkdir -p $(dir $@)
	@$(CC) -g3 $(OPT) -Iincludes -c $< -o $@

$(DRAW_BENCH_NAME): $(DRAW_BENCH_OBJS)
	@$(CC) $(DRAW_BENCH_OBJS) -lEGL -ldl -lpthread -o $(DRAW_BENCH_NAME)

bench-draw: $(DRAW_BENCH_NAME)
	@./$(DRAW_BENCH_NAME) $(if $(ARGS),$(ARGS),--gpu NVIDIA)

# no command is printed
.SILENT:

.PHONY: all clean fclean re headless headless-run params-example test test-gpu bench bench-chase bench-stress bench-gpu bench-draw

-include $(DEP_FILES)
-include $(HEADLESS_OBJS:.o=.d)
-include $(TEST_OBJS:.o=.d)
-include $(DRAW_BENCH_OBJS:.o=.d)
-include $(GPU_TEST_OBJS:.o=.d)
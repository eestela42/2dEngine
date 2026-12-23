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

sanitize = -fsanitize=address -fno-omit-frame-pointer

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
	@$(RM) $(NAME) $(HEADLESS_BASE) $(HEADLESS_BASE)-* $(TEST_BASE) $(TEST_BASE)-* $(BENCH_NAME) $(CHASE_BENCH_NAME)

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

HEADLESS_SRCS		:= $(shell find $(SRCS_DIR)/classes/World $(SRCS_DIR)/classes/ECS -name '*.cpp') \
						$(SRCS_DIR)/classes/Game/Player.cpp \
						$(SRCS_DIR)/classes/Game/Camera.cpp \
						$(SRCS_DIR)/classes/Game/Frustum.cpp \
						$(SRCS_DIR)/classes/Game/Sun.cpp \
						$(SRCS_DIR)/classes/Game/Gas.cpp \
						$(SRCS_DIR)/classes/Game/PlayerAnimation.cpp \
						$(SRCS_DIR)/classes/Game/Guns.cpp \
						$(SRCS_DIR)/classes/Game/Surface.cpp \
						$(SRCS_DIR)/classes/Game/EntityModels.cpp \
						$(SRCS_DIR)/classes/Game/Ragdoll.cpp \
						$(SRCS_DIR)/classes/Game/Parts.cpp \
						$(SRCS_DIR)/classes/Game/Skeleton.cpp \
						$(SRCS_DIR)/classes/Game/PlayerModel.cpp \
						$(SRCS_DIR)/classes/Game/GunList.cpp \
						$(SRCS_DIR)/classes/Game/Headless.cpp \
						$(SRCS_DIR)/classes/Game/Simulation.cpp \
						$(SRCS_DIR)/classes/Params.cpp \
						$(SRCS_DIR)/classes/Profiler.cpp \
						$(SRCS_DIR)/main.cpp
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

TEST_SRCS			:= $(shell find tests -name '*.cpp')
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

.SILENT:
		all

.PHONY: all clean fclean re headless headless-run params-example test bench bench-chase

-include $(DEP_FILES)
-include $(HEADLESS_OBJS:.o=.d)
-include $(TEST_OBJS:.o=.d)
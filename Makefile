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
	@$(CC) $(CFLAGS) -c $< -o $@

$(OBJS_DIR)/%.o: $(SRCS_DIR)/%.cpp
	@ echo "\t$(_YELLOW) compiling... $*.cpp$(_NC)"
	@$(CC) $(CFLAGS) -c $< -o $@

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
	@$(RM) $(NAME)

re: fclean all

################################################################################
#                                   Headless                                   #
################################################################################

# No window and no OpenGL : checks that the world runs.
# SAN=address or SAN=thread builds it apart, with the sanitizer.
TIME = 10
SAN =

ifeq ($(SAN),)
headless: $(NAME)
	@./$(NAME) --headless $(TIME)
else
headless:
	@$(MAKE) --no-print-directory NAME=$(OBJS_DIR)/headless-$(SAN) OBJS_DIR=$(OBJS_DIR)/$(SAN) \
		CFLAGS="$(CFLAGS) -O1 -fsanitize=$(SAN) -fno-omit-frame-pointer" $(OBJS_DIR)/headless-$(SAN)
	@setarch -R ./$(OBJS_DIR)/headless-$(SAN) --headless $(TIME)	# -R : TSan needs fixed addresses
endif

################################################################################
#                                    Tests                                     #
################################################################################

TEST_NAME = $(OBJS_DIR)/ecs_test
TEST_FILES = tests/ecs_test.cpp $(SRCS_DIR)/classes/ECS/ECS.cpp $(SRCS_DIR)/classes/ECS/Systems.cpp

# make test TEST_FLAGS="$(sanitize)" to check the memory
test:
	@$(CC) -std=c++17 -g3 -Wall -Wextra -Iincludes $(TEST_FLAGS) $(TEST_FILES) -o $(TEST_NAME) -lpthread
	@./$(TEST_NAME)

# The real rendering, on the CPU and in memory : no window, no GPU.
# The frames are saved in $(FRAMES). OFF_FLAGS="$(sanitize)" to check the memory.
FRAMES = $(OBJS_DIR)/frames
OFF_FLAGS =
OFF_NAME = $(OBJS_DIR)/offscreen

offscreen: $(CPP_OBJS) $(C_OBJS)
	@mkdir -p $(FRAMES)
	@$(CC) $(CFLAGS) $(OFF_FLAGS) tests/offscreen_glfw.cpp $(if $(OFF_FLAGS),$(CPP_FILES) $(C_FILES),$(CPP_OBJS) $(C_OBJS)) \
		$(IMGUI_FILES) -MF /dev/null -o $(OFF_NAME) -Llibs -lEGL -llmdb -lX11 -ldl -lpthread
	@OFFSCREEN_DIR=$(FRAMES) ./$(OFF_NAME)

.SILENT:
		all

.PHONY: all clean fclean re headless test offscreen

-include $(DEP_FILES)
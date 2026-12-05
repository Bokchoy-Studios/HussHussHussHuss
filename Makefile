# ---------------------------------------------------------------------------
#  Raylib 3D Editor - Makefile
#
#    make              build bin/editor
#    make run          build and run (from the project root)
#    make raylib       download + build raylib 5.5 into third_party/ (optional)
#    make clean
#
#  raylib is located in this order:
#    1. RAYLIB_PATH=/path/to/raylib      (expects src/raylib.h and src/libraylib.a)
#    2. third_party/raylib               (created by `make raylib`)
#    3. pkg-config (raylib.pc)
#    4. system-wide -lraylib
#
#  Options:  make DEBUG=1   (no optimisation, debug symbols)
# ---------------------------------------------------------------------------

TARGET := editor
SRC_DIR := src
BUILD_DIR := build
BIN_DIR := bin

SRCS := $(wildcard $(SRC_DIR)/*.cpp)
OBJS := $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)

CXXFLAGS += -std=c++17 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -MMD -MP
ifeq ($(DEBUG),1)
  CXXFLAGS += -O0 -g
else
  CXXFLAGS += -O2
endif

# ---- platform ----------------------------------------------------------------
ifeq ($(OS),Windows_NT)
  EXE := .exe
  PLATFORM_LIBS := -lopengl32 -lgdi32 -lwinmm -lshell32
  MKDIR = if not exist "$(subst /,\,$(1))" mkdir "$(subst /,\,$(1))"
  RM_RF = if exist "$(subst /,\,$(1))" rmdir /s /q "$(subst /,\,$(1))"
else
  EXE :=
  MKDIR = mkdir -p $(1)
  RM_RF = rm -rf $(1)
  UNAME_S := $(shell uname -s)
  ifeq ($(UNAME_S),Darwin)
    PLATFORM_LIBS := -framework OpenGL -framework Cocoa -framework IOKit -framework CoreAudio -framework CoreVideo
  else
    PLATFORM_LIBS := -lGL -lm -lpthread -ldl -lrt -lX11
  endif
endif

# ---- raylib discovery --------------------------------------------------------
LOCAL_RAYLIB := third_party/raylib

ifneq ($(RAYLIB_PATH),)
  RAYLIB_CFLAGS := -I$(RAYLIB_PATH)/src
  RAYLIB_LIBS := -L$(RAYLIB_PATH)/src -lraylib
else ifneq ($(wildcard $(LOCAL_RAYLIB)/src/libraylib.a),)
  RAYLIB_CFLAGS := -I$(LOCAL_RAYLIB)/src
  RAYLIB_LIBS := -L$(LOCAL_RAYLIB)/src -lraylib
else ifneq ($(shell pkg-config --exists raylib 2>/dev/null && echo yes),)
  RAYLIB_CFLAGS := $(shell pkg-config --cflags raylib)
  RAYLIB_LIBS := $(shell pkg-config --libs raylib)
else
  RAYLIB_CFLAGS :=
  RAYLIB_LIBS := -lraylib
endif

CPPFLAGS += $(RAYLIB_CFLAGS)
LDLIBS += $(RAYLIB_LIBS) $(PLATFORM_LIBS)

# ---- rules -------------------------------------------------------------------
.PHONY: all run clean raylib

all: $(BIN_DIR)/$(TARGET)$(EXE)

$(BIN_DIR)/$(TARGET)$(EXE): $(OBJS) | $(BIN_DIR)
	$(CXX) $(OBJS) -o $@ $(LDFLAGS) $(LDLIBS)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR) $(BIN_DIR):
	$(call MKDIR,$@)

run: all
	./$(BIN_DIR)/$(TARGET)$(EXE)

clean:
	$(call RM_RF,$(BUILD_DIR))
	$(call RM_RF,$(BIN_DIR))

# Optional helper: fetch and build raylib locally (needs git + a C compiler;
# on Linux also the X11/OpenGL dev packages).
raylib:
	git clone --depth 1 --branch 5.5 https://github.com/raysan5/raylib.git $(LOCAL_RAYLIB)
	$(MAKE) -C $(LOCAL_RAYLIB)/src PLATFORM=PLATFORM_DESKTOP

-include $(DEPS)

ifeq ($(OS),Windows_NT)
    UNAME_S := $(shell uname -s 2>/dev/null || echo Unknown)
    ifneq ($(findstring MINGW,$(UNAME_S)),)
        ENV_TYPE := MINGW
    else
        ENV_TYPE := WINDOWS_OTHER
    endif
else
    UNAME_S := $(shell uname -s)
    ifeq ($(UNAME_S),Linux)
        ENV_TYPE := LINUX
    endif
endif

ifeq ($(ENV_TYPE),LINUX)
	TPL = linux
	OBJDIR = ./obj
	LIB = libgui.a
	WX_CONFIG = wx-config
else ifeq ($(ENV_TYPE),MINGW)
	TPL = mingw
	OBJDIR = ./obj_mingw
	LIB = libgui_mingw.a
	WX_CONFIG = ../../lib/mingw/bin/wx-config
else ifeq ($(ENV_TYPE),WINDOWS_OTHER)
    $(error this build environment is not supported. Linux or MinGW-w64 are supported.)
endif

CXX := g++
AR := ar
ARFLAGS := rcs

CXXFLAGS := $(shell $(WX_CONFIG) --cxxflags) -Wall -std=c++17 -D_USE_MATH_DEFINES -DEIGEN_MPL2_ONLY
CFLAGS := -O2

TPL_DIR := ../../lib/$(TPL)
INCLUDE := -I. -I./generated -I$(TPL_DIR)/include -I$(TPL_DIR)/include/eigen3

CPPSOURCES = generated/logdecoderGuiBase.cpp
CPPOBJECTS = $(addprefix $(OBJDIR)/, $(CPPSOURCES:.cpp=.o))

.PHONY: all clean debug debug_nc

all: $(LIB)

$(LIB): $(CPPOBJECTS)
	@echo "build environment: $(ENV_TYPE)"
	$(AR) $(ARFLAGS) $@ $(CPPOBJECTS)

$(OBJDIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) -MMD $(INCLUDE) $(CFLAGS) $(DEF) $(CXXFLAGS) -c $< -o $@

-include $(wildcard $(OBJDIR)/*.d)
-include $(wildcard $(OBJDIR)/*/*.d)

clean:
	rm -rf $(OBJDIR)
	rm -f $(LIB)

debug:
	$(MAKE) clean
	$(MAKE) CFLAGS="-O0 -g -D__WXDEBUG__"

debug_nc:
	$(MAKE) CFLAGS="-O0 -g -D__WXDEBUG__"

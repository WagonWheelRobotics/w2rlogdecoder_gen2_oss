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
	LIBGUI = libgui.a
	TARGET = logdecoder2
	EXE_EXT =
	EXTRA_LIBS = -ldl
	CFLAGS2 =
	WX_CONFIG = wx-config
else ifeq ($(ENV_TYPE),MINGW)
	TPL = mingw
	OBJDIR = ./obj_mingw
	LIBGUI = libgui_mingw.a
	TARGET = logdecoder2.exe
	EXE_EXT = .exe
	EXTRA_LIBS = -lws2_32 -lwinmm -lgdiplus -lole32
	CFLAGS2 = -Wa,-mbig-obj
	WX_CONFIG = ../lib/mingw/bin/wx-config
	MAKENSIS = "C:\Program Files (x86)\NSIS\makensis.exe"
	NSIS_SCRIPT = win_installer/installer.nsi
else ifeq ($(ENV_TYPE),WINDOWS_OTHER)
    $(error this build environment is not supported. Linux or MinGW-w64 are supported.)
endif

CXX := g++
CC := gcc
CXXFLAGS := -std=c++17 -D_USE_MATH_DEFINES -DEIGEN_MPL2_ONLY
CFLAGS := -O2

TPL_DIR := ../lib/$(TPL)
WX_CXXFLAGS := $(shell $(WX_CONFIG) --cxxflags)
WX_LIBS := $(shell $(WX_CONFIG) --libs core,base,aui,net)

INCLUDE := -I. -I./gui -I./gui/generated -I./core -I./views -I./plugin_api \
           -I$(TPL_DIR)/include -I$(TPL_DIR)/include/eigen3 $(WX_CXXFLAGS) -Wall

LIBS := gui/$(LIBGUI) $(WX_LIBS) -lpthread -lm -lstdc++ -L$(TPL_DIR)/lib $(EXTRA_LIBS)

CORE_CPPSOURCES = \
	core/decoders/decoderRegistry.cpp \
	core/mappedFile.cpp \
	core/packetRepository.cpp \
	core/logDecoder.cpp \
	core/projectManager.cpp \
	core/schema/expressionEvaluator.cpp \
	core/schema/packetSchema.cpp \
	core/time/timeMask.cpp \
	core/time/timeSyncGraph.cpp

# Build-time extension hooks (empty in OSS builds; overridden by private overlay builds)
EXTRA_DECODER_SRC ?= core/decoders/extraDecoders.cpp
EXTRA_DECODER_INC ?=
EXTRA_DEF_DIRS ?=
EXTRA_DECODER_OBJ = $(OBJDIR)/core/decoders/extraDecoders.o

CPPSOURCES = \
	main.cpp \
	core/pluginManager.cpp \
	core/userStorage.cpp \
	views/mainFrame.cpp \
	views/mdiWorkspacePanel.cpp \
	views/logLoadStatusPanel.cpp \
	views/addLogDialog.cpp \
	views/projectTreePanel.cpp \
	views/packetGridPanel.cpp \
	views/plotPanel.cpp \
	views/mapPanel.cpp \
	views/mapTrackDialog.cpp \
	views/timeSyncDialog.cpp \
	views/postProcessDialog.cpp \
	$(CORE_CPPSOURCES)

CSOURCES =

CPPOBJECTS = $(addprefix $(OBJDIR)/, $(CPPSOURCES:.cpp=.o))
COBJECTS = $(addprefix $(OBJDIR)/, $(CSOURCES:.c=.o))

.PHONY: all clean debug debug_nc plugins test deploy oss installer

all: $(TARGET)

test: $(addprefix $(OBJDIR)/, $(CORE_CPPSOURCES:.cpp=.o)) $(EXTRA_DECODER_OBJ)
	$(CXX) $(CFLAGS2) $(CXXFLAGS) $(CFLAGS) -Wall -I. -I./core -I./plugin_api -I$(TPL_DIR)/include -I$(TPL_DIR)/include/eigen3 tests/test_core.cpp $^ -o test_core$(EXE_EXT) -lpthread -lm $(if $(filter LINUX,$(ENV_TYPE)),-ldl,)
	./test_core$(EXE_EXT)

$(TARGET): $(CPPOBJECTS) $(COBJECTS) $(EXTRA_DECODER_OBJ) gui/$(LIBGUI)
	$(CXX) $(CFLAGS2) $(CXXFLAGS) $(CFLAGS) $(DEF) -o $@ $(CPPOBJECTS) $(COBJECTS) $(EXTRA_DECODER_OBJ) $(LIBS)

$(EXTRA_DECODER_OBJ): $(EXTRA_DECODER_SRC)
	@mkdir -p $(dir $@)
	$(CXX) $(CFLAGS2) -MMD $(INCLUDE) $(EXTRA_DECODER_INC) $(CFLAGS) $(DEF) $(CXXFLAGS) -c $< -o $@

$(OBJDIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CFLAGS2) -MMD $(INCLUDE) $(CFLAGS) $(DEF) $(CXXFLAGS) -c $< -o $@

$(OBJDIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) -MMD -I. -I./core $(CFLAGS) $(DEF) -c $< -o $@

-include $(wildcard $(OBJDIR)/*.d)
-include $(wildcard $(OBJDIR)/*/*.d)
-include $(wildcard $(OBJDIR)/*/*/*.d)

gui/$(LIBGUI):
	$(MAKE) -C gui

plugins:
	$(MAKE) -C plugins

clean:
	rm -rf $(OBJDIR)
	rm -f $(TARGET)
	$(MAKE) -C gui clean
	$(MAKE) -C plugins clean

debug:
	$(MAKE) clean
	$(MAKE) -C gui debug
	$(MAKE) CFLAGS="-O0 -g -D__WXDEBUG__"

debug_nc:
	$(MAKE) -C gui debug_nc
	$(MAKE) CFLAGS="-O0 -g -D__WXDEBUG__"

deploy: all plugins
	@echo "build environment: $(ENV_TYPE)"
	mkdir -p ./dist/plugins
	rm -rf ./dist/definitions
	mkdir -p ./dist/definitions
	cp -f $(TARGET) ./dist/
	if [ -d ./definitions ]; then cp -rf ./definitions/* ./dist/definitions/ 2>/dev/null || true; fi
	for d in $(EXTRA_DEF_DIRS); do if [ -d "$$d" ]; then cp -rf "$$d"/* ./dist/definitions/ 2>/dev/null || true; fi; done
ifeq ($(ENV_TYPE),MINGW)
	cp -f $(TPL_DIR)/bin/wxbase32u_gcc_custom.dll ./dist/
	cp -f $(TPL_DIR)/bin/wxbase32u_net_gcc_custom.dll ./dist/
	cp -f $(TPL_DIR)/bin/wxmsw32u_core_gcc_custom.dll ./dist/
	cp -f $(TPL_DIR)/bin/wxmsw32u_aui_gcc_custom.dll ./dist/
	ldd ./dist/$(TARGET) | grep -v 'not found' | grep -i -v '/c/windows' | awk '$$3 ~ /^\// && $$3 !~ /\/dist\// {print $$3}' | sort -u | xargs -r -I {} cp -f {} ./dist/
endif

oss:
ifeq ($(ENV_TYPE),MINGW)
	bash win_installer/collect_oss_licenses.sh
else ifeq ($(ENV_TYPE),LINUX)
	bash deb_packager/collect_oss_licenses.sh
else ifeq ($(ENV_TYPE),WINDOWS_OTHER)
	$(error this build environment is not supported. Linux or MinGW-w64 are supported.)
endif

installer: deploy oss
ifeq ($(ENV_TYPE),MINGW)
	$(MAKENSIS) $(NSIS_SCRIPT)
else ifeq ($(ENV_TYPE),LINUX)
	bash deb_packager/build_deb.sh
else ifeq ($(ENV_TYPE),WINDOWS_OTHER)
	$(error this build environment is not supported. Linux or MinGW-w64 are supported.)
endif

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
	SHARED_EXT = .so
	SHARED_FLAGS = -shared -fPIC
	OBJDIR = ./obj
else ifeq ($(ENV_TYPE),MINGW)
	TPL = mingw
	SHARED_EXT = .dll
	SHARED_FLAGS = -shared
	OBJDIR = ./obj_mingw
else ifeq ($(ENV_TYPE),WINDOWS_OTHER)
    $(error this build environment is not supported. Linux or MinGW-w64 are supported.)
endif

CXX := g++
TPL_DIR := ../../lib/$(TPL)
OUTDIR := ../dist/plugins

CXXFLAGS := -std=c++17 -O2 -Wall -D_USE_MATH_DEFINES -DEIGEN_MPL2_ONLY -DLOGDECODER_PLUGIN_EXPORT \
            -I../plugin_api -I../core -I$(TPL_DIR)/include -I$(TPL_DIR)/include/eigen3

PLUGINS := \
	$(OUTDIR)/plugin_imu_temp$(SHARED_EXT) \
	$(OUTDIR)/plugin_imu_scale$(SHARED_EXT) \
	$(OUTDIR)/plugin_imu_cmp$(SHARED_EXT) \
	$(OUTDIR)/plugin_hdg_cmp$(SHARED_EXT) \
	$(OUTDIR)/plugin_ins_cmp$(SHARED_EXT) \
	$(OUTDIR)/plugin_posvel_cmp$(SHARED_EXT) \
	$(OUTDIR)/plugin_imu_allan$(SHARED_EXT) \
	$(OUTDIR)/plugin_imu_cor$(SHARED_EXT) \
	$(OUTDIR)/plugin_ins_reproj$(SHARED_EXT)

.PHONY: all clean

all: $(PLUGINS)

$(OUTDIR)/plugin_imu_temp$(SHARED_EXT): imu_temp/pluginImuTemp.cpp
	@mkdir -p $(OUTDIR)
	$(CXX) $(SHARED_FLAGS) $(CXXFLAGS) $< -o $@ -lm

$(OUTDIR)/plugin_imu_scale$(SHARED_EXT): imu_scale/pluginImuScale.cpp
	@mkdir -p $(OUTDIR)
	$(CXX) $(SHARED_FLAGS) $(CXXFLAGS) $< -o $@ -lm

$(OUTDIR)/plugin_imu_cmp$(SHARED_EXT): imu_cmp/pluginImuCmp.cpp
	@mkdir -p $(OUTDIR)
	$(CXX) $(SHARED_FLAGS) $(CXXFLAGS) $< -o $@ -lm

$(OUTDIR)/plugin_hdg_cmp$(SHARED_EXT): hdg_cmp/pluginHdgCmp.cpp
	@mkdir -p $(OUTDIR)
	$(CXX) $(SHARED_FLAGS) $(CXXFLAGS) $< -o $@ -lm

$(OUTDIR)/plugin_ins_cmp$(SHARED_EXT): ins_cmp/pluginInsCmp.cpp
	@mkdir -p $(OUTDIR)
	$(CXX) $(SHARED_FLAGS) $(CXXFLAGS) $< -o $@ -lm

$(OUTDIR)/plugin_posvel_cmp$(SHARED_EXT): posvel_cmp/pluginPosvelCmp.cpp
	@mkdir -p $(OUTDIR)
	$(CXX) $(SHARED_FLAGS) $(CXXFLAGS) $< -o $@ -lm

$(OUTDIR)/plugin_imu_allan$(SHARED_EXT): imu_allan/pluginImuAllan.cpp
	@mkdir -p $(OUTDIR)
	$(CXX) $(SHARED_FLAGS) $(CXXFLAGS) $< -o $@ -lm

$(OUTDIR)/plugin_imu_cor$(SHARED_EXT): imu_cor/pluginImuCor.cpp
	@mkdir -p $(OUTDIR)
	$(CXX) $(SHARED_FLAGS) $(CXXFLAGS) $< -o $@ -lm

$(OUTDIR)/plugin_ins_reproj$(SHARED_EXT): ins_reproj/pluginInsReproj.cpp
	@mkdir -p $(OUTDIR)
	$(CXX) $(SHARED_FLAGS) $(CXXFLAGS) $< -o $@ -lm

clean:
	rm -rf $(OBJDIR)
	rm -f $(OUTDIR)/*$(SHARED_EXT)

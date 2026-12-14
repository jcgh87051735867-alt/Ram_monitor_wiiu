.SUFFIXES:

ifeq ($(strip $(DEVKITPPC)),)
$(error "Please set DEVKITPPC in your environment. export DEVKITPPC=<path to>/devkitPPC")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPPC)/wiiu_rules

TARGET      := ram_monitor
BUILD       := build
SOURCES     := src
INCLUDES    := include

CXXFLAGS    := -O2 -Wall -std=gnu++20 $(MACHDEP) -I$(WUT_ROOT)/include -I$(PORTLIBS)/include
LDFLAGS     := -L$(WUT_ROOT)/lib -L$(PORTLIBS)/lib $(MACHDEP) -specs=$(WUT_ROOT)/share/wups.specs
LIBS        := -lwups -lnotifications -lwut

CPPFILES    := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
OFILES      := $(CPPFILES:.cpp=.o)

export VPATH := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))

.PHONY: all clean

all: $(TARGET).wps

$(TARGET).wps: $(BUILD)/$(TARGET).elf
	elf2rpl $< $@
	@echo "Compilado con exito: $(TARGET).wps"

$(BUILD)/$(TARGET).elf: $(addprefix $(BUILD)/,$(OFILES))
	@mkdir -p $(BUILD)
	$(CXX) $(LDFLAGS) $^ $(LIBS) -o $@

$(BUILD)/%.o: %.cpp
	@mkdir -p $(BUILD)
	$(CXX) -MMD -MP -c $(CXXFLAGS) $< -o $@

clean:
	rm -rf $(BUILD) $(TARGET).wps

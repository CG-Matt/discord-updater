.PHONY: all clean

CC			= gcc
CCFLAGS		= -Wall -Wextra -s -O2 -Iinclude -Llib
LIBS		= -lcurl -lsap
PROG_NAME	= discord-updater

SRC_DIR		= src
INC_DIR		= include
BUILD_DIR	= build

SRC			= $(wildcard $(SRC_DIR)/*.c)
INC			= $(wildcard $(SRC_DIR)/*.h) $(wildcard $(INC_DIR)/*.h)

all: $(BUILD_DIR)/$(PROG_NAME)

$(BUILD_DIR)/$(PROG_NAME): $(SRC) $(INC) | $(BUILD_DIR)
	$(CC) $(CCFLAGS) -o $@ $(SRC) $(LIBS)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

clean:
	rm -rf $(BUILD_DIR)
# Makefile for LangOS Distributed File System

CC = gcc
CFLAGS = -Wall -Wextra -pthread -g -I./include
LDFLAGS = -pthread

# Directories
SRC_DIR = src
INC_DIR = include
BIN_DIR = bin
OBJ_DIR = obj
LOG_DIR = logs
STORAGE_DIR = storage
METADATA_DIR = metadata

# Source files
COMMON_SRCS = $(SRC_DIR)/utils.c $(SRC_DIR)/protocol.c
DATA_STRUCT_SRCS = $(SRC_DIR)/trie.c $(SRC_DIR)/cache.c $(SRC_DIR)/file_manager.c
NS_SRCS = $(SRC_DIR)/name_server.c $(COMMON_SRCS) $(DATA_STRUCT_SRCS)
SS_SRCS = $(SRC_DIR)/storage_server.c $(COMMON_SRCS) $(SRC_DIR)/file_manager.c
CLIENT_SRCS = $(SRC_DIR)/client.c $(COMMON_SRCS)

# Object files
NS_OBJS = $(NS_SRCS:$(SRC_DIR)/%.c=$(OBJ_DIR)/%.o)
SS_OBJS = $(SS_SRCS:$(SRC_DIR)/%.c=$(OBJ_DIR)/%.o)
CLIENT_OBJS = $(CLIENT_SRCS:$(SRC_DIR)/%.c=$(OBJ_DIR)/%.o)

# Executables
NAME_SERVER = $(BIN_DIR)/name_server
STORAGE_SERVER = $(BIN_DIR)/storage_server
CLIENT = $(BIN_DIR)/client

# Default target
all: directories $(NAME_SERVER) $(STORAGE_SERVER) $(CLIENT)

# Create necessary directories
directories:
	@mkdir -p $(BIN_DIR)
	@mkdir -p $(OBJ_DIR)
	@mkdir -p $(LOG_DIR)
	@mkdir -p $(STORAGE_DIR)
	@mkdir -p $(METADATA_DIR)

# Build Name Server
$(NAME_SERVER): $(NS_OBJS)
	@echo "Linking Name Server..."
	$(CC) $(LDFLAGS) -o $@ $^
	@echo "Name Server built successfully!"

# Build Storage Server
$(STORAGE_SERVER): $(SS_OBJS)
	@echo "Linking Storage Server..."
	$(CC) $(LDFLAGS) -o $@ $^
	@echo "Storage Server built successfully!"

# Build Client
$(CLIENT): $(CLIENT_OBJS)
	@echo "Linking Client..."
	$(CC) $(LDFLAGS) -o $@ $^
	@echo "Client built successfully!"

# Compile source files to object files
$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	@echo "Compiling $<..."
	@mkdir -p $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# Clean build artifacts
clean:
	@echo "Cleaning build artifacts..."
	rm -rf $(BIN_DIR) $(OBJ_DIR)
	@echo "Clean complete!"

# Clean everything including logs and storage
distclean: clean
	@echo "Cleaning logs and storage..."
	rm -rf $(LOG_DIR)/* $(STORAGE_DIR)/* $(METADATA_DIR)/*
	@echo "Complete cleanup done!"

# Run Name Server (default port 8080)
run-ns:
	./$(NAME_SERVER) 8080

# Run Storage Server (requires NM IP, NM port, client port, storage path)
run-ss:
	./$(STORAGE_SERVER) 127.0.0.1 8080 8081 ./storage

# Run Client
run-client:
	./$(CLIENT) 127.0.0.1 8080

# Help
help:
	@echo "LangOS Distributed File System - Build System"
	@echo ""
	@echo "Available targets:"
	@echo "  all          - Build all components (default)"
	@echo "  clean        - Remove build artifacts"
	@echo "  distclean    - Remove all generated files including logs"
	@echo "  run-ns       - Run Name Server on port 8080"
	@echo "  run-ss       - Run Storage Server"
	@echo "  run-client   - Run Client"
	@echo "  help         - Show this help message"
	@echo ""
	@echo "Manual execution:"
	@echo "  Name Server:    ./bin/name_server <port>"
	@echo "  Storage Server: ./bin/storage_server <nm_ip> <nm_port> <client_port> <storage_path>"
	@echo "  Client:         ./bin/client <nm_ip> <nm_port>"

.PHONY: all clean distclean directories run-ns run-ss run-client help

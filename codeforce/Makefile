# Compiler and flags settings
CXX      := g++
CXXFLAGS := -std=c++20 -O2 -Wall -Wextra

# Configuration directories and files
BUILD_DIR     := build
INPUT_FILE    := input.txt
EXPECTED_FILE := output.txt

# Terminal escape sequences for colored output
COLOR_RESET  := \033[0m
COLOR_GREEN  := \033[1;32m
COLOR_RED    := \033[1;31m
COLOR_YELLOW := \033[1;33m
COLOR_BLUE   := \033[1;34m

# Disable implicit rules and suffixes for speed and to avoid target conflicts
.SUFFIXES:
.DEFAULT_GOAL := help

.PHONY: all clean help

help:
	@printf "Competitive Programming Makefile\n"
	@printf "Usage:\n"
	@printf "  make <problem_name>  - Compile to $(BUILD_DIR)/, run, compare against $(EXPECTED_FILE), and clean up\n"
	@printf "  make clean           - Remove the $(BUILD_DIR) directory and other temp files\n"
	@printf "  make help            - Display this help message\n"

all: help

# Prevent Make from deleting source files or treating them as intermediate
.PRECIOUS: %.cpp

# Pattern rule: compiles and runs a test for <problem_name> from <problem_name>.cpp
%: %.cpp
	@# Ensure test files exist to prevent runtime errors in comparison
	@if [ ! -f $(INPUT_FILE) ]; then \
		printf "$(COLOR_YELLOW)Warning: $(INPUT_FILE) not found. Creating empty $(INPUT_FILE).$(COLOR_RESET)\n"; \
		touch $(INPUT_FILE); \
	fi
	@if [ ! -f $(EXPECTED_FILE) ]; then \
		printf "$(COLOR_YELLOW)Warning: $(EXPECTED_FILE) not found. Creating empty $(EXPECTED_FILE).$(COLOR_RESET)\n"; \
		touch $(EXPECTED_FILE); \
	fi
	@# Ensure the build directory exists
	@mkdir -p $(BUILD_DIR)
	@printf "$(COLOR_BLUE)Compiling $< to $(BUILD_DIR)/$*...$(COLOR_RESET)\n"
	@if ! $(CXX) $(CXXFLAGS) $< -o $(BUILD_DIR)/$*; then \
		printf "$(COLOR_RED)Compilation failed.$(COLOR_RESET)\n"; \
		exit 1; \
	fi
	@printf "$(COLOR_BLUE)Running $(BUILD_DIR)/$* with $(INPUT_FILE)...$(COLOR_RESET)\n"
	@# Execute the binary, redirect stderr to stdout, and capture exit status inline
	@RESULT=$$(./$(BUILD_DIR)/$* < $(INPUT_FILE) 2>&1; printf "__EXIT_STATUS__:%d" $$?); \
	EXIT_CODE=$${RESULT##*__EXIT_STATUS__:}; \
	ACTUAL_OUT=$${RESULT%__EXIT_STATUS__:*}; \
	rm -f $(BUILD_DIR)/$*; \
	if [ "$$EXIT_CODE" -ne 0 ]; then \
		printf "$(COLOR_RED)Runtime Error! Program exited with status %s$(COLOR_RESET)\n" "$$EXIT_CODE"; \
		printf "$(COLOR_YELLOW)--- Output before crash ---$(COLOR_RESET)\n"; \
		printf '%s' "$$ACTUAL_OUT"; \
		printf "\n$(COLOR_YELLOW)---------------------------$(COLOR_RESET)\n"; \
		exit $$EXIT_CODE; \
	fi; \
	if printf '%s' "$$ACTUAL_OUT" | diff -q $(EXPECTED_FILE) - >/dev/null 2>&1; then \
		printf "$(COLOR_GREEN)✔ TEST PASSED$(COLOR_RESET)\n\n"; \
		printf "$(COLOR_YELLOW)==================================================$(COLOR_RESET)\n"; \
		printf "$(COLOR_BLUE)--- Expected Output ($(EXPECTED_FILE)) ---$(COLOR_RESET)\n"; \
		cat $(EXPECTED_FILE); \
		printf "\n"; \
		printf "$(COLOR_BLUE)--- Actual Output ---$(COLOR_RESET)\n"; \
		printf '%s' "$$ACTUAL_OUT"; \
		printf "\n"; \
		printf "$(COLOR_YELLOW)==================================================$(COLOR_RESET)\n"; \
	else \
		printf "$(COLOR_RED)✘ TEST FAILED$(COLOR_RESET)\n\n"; \
		printf "$(COLOR_YELLOW)==================================================$(COLOR_RESET)\n"; \
		printf "$(COLOR_BLUE)--- Expected Output ($(EXPECTED_FILE)) ---$(COLOR_RESET)\n"; \
		cat $(EXPECTED_FILE); \
		printf "\n"; \
		printf "$(COLOR_BLUE)--- Actual Output ---$(COLOR_RESET)\n"; \
		printf '%s' "$$ACTUAL_OUT"; \
		printf "\n"; \
		printf "$(COLOR_BLUE)--- Differences (diff -u) ---$(COLOR_RESET)\n"; \
		printf '%s' "$$ACTUAL_OUT" | diff -u $(EXPECTED_FILE) - || true; \
		printf "$(COLOR_YELLOW)==================================================$(COLOR_RESET)\n"; \
		exit 1; \
	fi

clean:
	@printf "Cleaning up build artifacts and temporary files...\n"
	@for file in *.cpp; do \
		if [ -f "$$file" ]; then \
			bin=$${file%.cpp}; \
			if [ -f "$$bin" ] && [ -x "$$bin" ]; then \
				printf "Removing legacy executable: %s\n" "$$bin"; \
				rm -f "$$bin"; \
			fi; \
		fi; \
	done
	@rm -rf $(BUILD_DIR) a.out *.o *.dSYM

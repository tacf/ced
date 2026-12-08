CMAKE ?= cmake
BUILD ?= build
TYPE ?= RelWithDebInfo
JOBS ?= 4
FETCH ?= ON
CMAKE_ARGS ?=
FONT ?= $(shell fc-match -f '%{file}' 'sans:fontformat=TrueType' 2>/dev/null)
EXE ?= $(BUILD)/ced_editor

.PHONY: all configure build run debug release clean help
all: build ## Configure and build (fetch missing dependencies)

configure:
	$(CMAKE) -S . -B "$(BUILD)" -DCMAKE_BUILD_TYPE=$(TYPE) -DCED_BUILD_EDITOR=ON -DBUILD_TESTING=ON -DFC_FETCH_DEPS=$(FETCH) $(CMAKE_ARGS)

build: configure
	$(CMAKE) --build "$(BUILD)" --config $(TYPE) --parallel $(JOBS) --target ced_editor

run: build ## Build and launch (FONT=/path/to/font.ttf)
	@test -n "$(FONT)" && test -f "$(FONT)" || { echo 'Set FONT=/path/to/font.ttf'; exit 1; }
	"$(EXE)" "$(FONT)"

debug: ## Debug build
	$(MAKE) build TYPE=Debug

release: ## Release build
	$(MAKE) build TYPE=Release

clean: ## Cleanup build files
	$(CMAKE) -E rm -rf "$(BUILD)"

help: # Show this help message
	@grep -E '^[a-zA-Z_-]+:.*?## .*$$' $(MAKEFILE_LIST) | awk 'BEGIN {FS = ":.*?## "}; {printf "\033[36m%-30s\033[0m %s\n", $$1, $$2}'
	@printf 'Options: JOBS=4 FETCH=OFF TYPE=Debug BUILD=build CMAKE_ARGS="..."\n'
.PHONY: build full run check test headless
build:
	cmake --preset lightweight
	cmake --build --preset lightweight
full:
	cmake --preset full
	cmake --build --preset full
run: build
	./build/lightweight/shiny examples/lantern
check: build
	./build/lightweight/shiny --check examples/lantern
test: build
	ctest --preset lightweight --output-on-failure
headless:
	cmake --preset headless
	cmake --build --preset headless
	ctest --preset headless --output-on-failure

BUILD_DIR ?= build
CMAKE ?= cmake

.PHONY: symsala salac test clean
.DEFAULT_GOAL := symsala

symsala:
	$(CMAKE) -S . -B $(BUILD_DIR)
	$(CMAKE) --build $(BUILD_DIR) --target symsala

salac:
	$(CMAKE) -S . -B $(BUILD_DIR)
	$(CMAKE) --build $(BUILD_DIR) --target salac

test:
	$(CMAKE) -S . -B $(BUILD_DIR) -DBUILD_TESTING=ON
	$(CMAKE) --build $(BUILD_DIR) --target symsala-unit-tests
	ctest --test-dir $(BUILD_DIR) -L unit --output-on-failure

clean:
	$(CMAKE) -E rm -rf $(BUILD_DIR)

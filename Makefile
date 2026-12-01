BUILD_DIR ?= build
CMAKE ?= cmake

.PHONY: symsala salac benchmarks unit integration test clean
.DEFAULT_GOAL := symsala

symsala:
	$(CMAKE) -S . -B $(BUILD_DIR)
	$(CMAKE) --build $(BUILD_DIR) --target symsala

salac:
	$(CMAKE) -S . -B $(BUILD_DIR)
	$(CMAKE) --build $(BUILD_DIR) --target salac

benchmarks:
	$(CMAKE) -P data/fetch-sv-benchmarks.cmake

unit:
	$(CMAKE) -S . -B $(BUILD_DIR) -DBUILD_TESTING=ON -DSYMSALA_ENABLE_INTEGRATION_TESTS=OFF
	$(CMAKE) --build $(BUILD_DIR) --target symsala-unit-tests
	ctest --test-dir $(BUILD_DIR) -L unit --output-on-failure

integration:
	$(CMAKE) -S . -B $(BUILD_DIR) -DBUILD_TESTING=ON -DSYMSALA_ENABLE_INTEGRATION_TESTS=ON
	$(CMAKE) --build $(BUILD_DIR) --target symsala-integration-tests
	ctest --test-dir $(BUILD_DIR) -L integration --output-on-failure

test:
	$(MAKE) unit
	$(MAKE) integration

clean:
	$(CMAKE) -E rm -rf $(BUILD_DIR)

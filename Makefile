BUILD_DIR ?= build
CMAKE ?= cmake

.PHONY: symsala salac clean
.DEFAULT_GOAL := symsala

symsala:
	$(CMAKE) -S . -B $(BUILD_DIR)
	$(CMAKE) --build $(BUILD_DIR) --target symsala

salac:
	$(CMAKE) -S . -B $(BUILD_DIR)
	$(CMAKE) --build $(BUILD_DIR) --target salac

clean:
	$(CMAKE) -E rm -rf $(BUILD_DIR)

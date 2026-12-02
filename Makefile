# RB-04 EMS node (ESP32-S3). See docs/requirements/00-architecture.md section 13.
SHELL := /bin/bash
PORT ?= /dev/ttyUSB0
IDF_EXPORT ?= $(firstword $(wildcard $(HOME)/.espressif/tools/activate_idf_v5.5.5.sh $(HOME)/esp/esp-idf/export.sh))
IDF_ENV := $(if $(IDF_PATH),,. $(IDF_EXPORT) >/dev/null 2>&1 &&)
SRC_FMT := $(shell find main components test -name '*.c' -o -name '*.h' 2>/dev/null)
HOST_FLAGS ?=

.PHONY: build test test-asan fmt fmt-check check-core ci flash monitor clean

build:
	$(IDF_ENV) { grep -q 'CONFIG_IDF_TARGET="esp32s3"' sdkconfig 2>/dev/null || idf.py set-target esp32s3; } && idf.py build

test:
	cmake -S test/host -B build-host -DCMAKE_BUILD_TYPE=Debug $(HOST_FLAGS)
	cmake --build build-host
	ctest --test-dir build-host --output-on-failure

test-asan:
	$(MAKE) test HOST_FLAGS="-DEMS_SANITIZE=ON"

fmt:
	$(IDF_ENV) clang-format -i $(SRC_FMT)

fmt-check:
	$(IDF_ENV) clang-format --dry-run -Werror $(SRC_FMT)

check-core:
	@! grep -rEn '#include *[<"](esp_|freertos/|driver/|sdkconfig)' components/ems_core \
	  && echo "check-core: ok"

ci: fmt-check check-core test-asan build

flash:
	$(IDF_ENV) idf.py -p $(PORT) flash

monitor:
	$(IDF_ENV) idf.py -p $(PORT) monitor

clean:
	rm -rf build build-host

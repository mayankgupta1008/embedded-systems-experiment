# Shortcuts for PlatformIO commands. Run `make help` to list them.
# Board: default_envs from platformio.ini, or pick one per command:
#   make flash ENV=esp32_dev

ENV ?=
PIO_ENV := $(if $(ENV),-e $(ENV),)

.PHONY: build build-all clean verbose flash flash-ota monitor ports boards deps help

build:      ## Build firmware (plain `make` runs this)
	pio run $(PIO_ENV)

build-all:  ## Build every board in platformio.ini
	pio run -e esp01_usb -e nodemcu -e esp32_dev -e uno

clean:      ## Delete build output
	pio run -t clean $(PIO_ENV)

verbose:    ## Build and show full compiler commands
	pio run -v $(PIO_ENV)

flash:      ## Build + upload over USB
	pio run -t upload $(PIO_ENV)

flash-ota:  ## Upload over WiFi: make flash-ota IP=192.168.1.50
	@test -n "$(IP)" || { echo "usage: make flash-ota IP=<board-ip>"; exit 1; }
	pio run -e esp01_ota -t upload --upload-port $(IP)

monitor:    ## Serial monitor (115200 baud)
	pio device monitor

ports:      ## List serial ports
	pio device list

boards:     ## Show project config
	pio project config

deps:       ## List installed packages
	pio pkg list

help:       ## List these commands
	@grep -E '^[a-z-]+:.*## ' $(MAKEFILE_LIST) | awk -F':.*## ' '{printf "  make %-10s %s\n", $$1, $$2}'

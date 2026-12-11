# Shortcuts for PlatformIO commands. Run `make help` to list them.
HOST ?= photodrive.local

.PHONY: build flash monitor clean ports dav-test help

build:      ## Build firmware (plain `make` runs this)
	pio run

flash:      ## Build + upload over USB
	pio run -t upload

monitor:    ## Serial monitor (baud from platformio.ini)
	pio device monitor

clean:      ## Delete build output
	pio run -t clean

ports:      ## List serial ports
	pio device list

dav-test:   ## WebDAV checks on the device: make dav-test [HOST=photodrive.local]
	python3 -I tools/dav_test.py $(HOST)

help:       ## List these commands
	@grep -E '^[a-z-]+:.*## ' $(MAKEFILE_LIST) | awk -F':.*## ' '{printf "  make %-10s %s\n", $$1, $$2}'

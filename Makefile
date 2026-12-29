BLOOD ?= blood
VERSION ?= 0.0.0
ARCHIVE := osviz-v$(VERSION)-linux-x86_64.tar.gz
VIEWER_HEADERS := viewer/native/system
SOURCE_HEADERS := source/native/system
PIPEWIRE_INCLUDES ?= $(shell pkg-config --variable=includedir libpipewire-0.3)
PROTOCOLS := $(wildcard source/native/protocols/*.xml)
GENERATED := $(PROTOCOLS:.xml=.c) $(PROTOCOLS:.xml=.h)

.PHONY: all check test source viewer headers packages

all: source viewer

check: $(GENERATED) headers
	$(BLOOD) check
	$(BLOOD) lint

test: $(GENERATED) headers
	$(BLOOD) test

source: $(GENERATED) headers
	mkdir -p build
	$(BLOOD) build source.main -o build/osviz-source

viewer: $(GENERATED) headers
	mkdir -p build
	$(BLOOD) build viewer.main -o build/osviz-viewer

%.c: %.xml
	wayland-scanner private-code $< $@

%.h: %.xml
	wayland-scanner client-header $< $@

headers:
	mkdir -p $(VIEWER_HEADERS)/glib $(VIEWER_HEADERS)/graphene $(SOURCE_HEADERS)/glib
	cp -u $$(pkg-config --variable=libdir glib-2.0)/glib-2.0/include/*.h $(VIEWER_HEADERS)/glib/
	cp -u $$(pkg-config --variable=libdir glib-2.0)/glib-2.0/include/*.h $(SOURCE_HEADERS)/glib/
	cp -u $$(pkg-config --variable=libdir graphene-1.0)/graphene-1.0/include/*.h $(VIEWER_HEADERS)/graphene/
	cp -ru $(PIPEWIRE_INCLUDES)/pipewire-0.3 $(PIPEWIRE_INCLUDES)/spa-0.2 $(SOURCE_HEADERS)/

packages:
	rm -rf dist
	mkdir dist
	tar -czf dist/$(ARCHIVE) -C build osviz-source osviz-viewer -C .. LICENSE README.md
	for format in deb rpm archlinux; do \
		for program in source viewer; do \
			VERSION=$(VERSION) nfpm package --config packaging/$$program.yaml --packager $$format --target dist/ || exit 1; \
		done; \
	done
	cp install.sh dist/
	cd dist && sha256sum * > SHA256SUMS

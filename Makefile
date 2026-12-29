BLOOD ?= blood
VERSION ?= 0.0.0
ARCHIVE := osviz-v$(VERSION)-linux-x86_64.tar.gz
SYSTEM_HEADERS := viewer/native/system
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
	mkdir -p $(SYSTEM_HEADERS)/glib $(SYSTEM_HEADERS)/graphene
	cp -u $$(pkg-config --variable=libdir glib-2.0)/glib-2.0/include/*.h $(SYSTEM_HEADERS)/glib/
	cp -u $$(pkg-config --variable=libdir graphene-1.0)/graphene-1.0/include/*.h $(SYSTEM_HEADERS)/graphene/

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

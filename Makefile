BINARY   := bs2pro
VERSION  ?= $(shell git describe --tags --always --dirty 2>/dev/null || echo 0.1.0)
GO       ?= go
GOFLAGS  := -trimpath
LDFLAGS  := -s -w -X main.version=$(VERSION)
PREFIX   ?= /usr

.PHONY: all build test vet clean install

all: build

build:
	CGO_ENABLED=0 $(GO) build $(GOFLAGS) -ldflags '$(LDFLAGS)' -o $(BINARY) ./cmd/bs2pro

test:
	$(GO) test ./...

vet:
	$(GO) vet ./...

clean:
	rm -f $(BINARY)

install: build
	install -Dm755 $(BINARY) $(DESTDIR)$(PREFIX)/bin/$(BINARY)
	install -Dm644 udev/90-flydigi-bs2pro.rules $(DESTDIR)$(PREFIX)/lib/udev/rules.d/90-flydigi-bs2pro.rules
	install -Dm644 systemd/bs2pro.service $(DESTDIR)$(PREFIX)/lib/systemd/system/bs2pro.service

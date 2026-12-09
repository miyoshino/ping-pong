ROOT := $(abspath ..)
OUTPUT := $(ROOT)/build/udp_app
CFLAGS := -O2 -std=gnu11 -Wall -Wextra

.PHONY: all static
all: $(OUTPUT)/sender $(OUTPUT)/receiver
static: $(OUTPUT)/sender-static $(OUTPUT)/receiver-static

$(OUTPUT)/%: %.c network.h
	mkdir -p $(OUTPUT)
	$(CC) $(CFLAGS) $< -o $@

$(OUTPUT)/%-static: %.c network.h
	mkdir -p $(OUTPUT)
	$(CC) -static $(CFLAGS) $< -o $@

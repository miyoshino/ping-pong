ROOT := $(abspath ..)
NETBLOCKS := $(ROOT)/net-blocks

# どの schedule で生成したプロトコルを使うか。make SCHEDULE=reliable のように指定する。
# 生成物とビルド結果は同じディレクトリ build/schedules/<SCHEDULE>/ に置く。
SCHEDULE ?= udp-oe
GENERATED := $(ROOT)/build/schedules/$(SCHEDULE)
OUTPUT := $(GENERATED)

CFLAGS := -O2 -std=gnu11 -fno-strict-aliasing
INCLUDES := -I$(NETBLOCKS)/runtime -I$(GENERATED)
COMMON := linux_runtime.c routing.c $(GENERATED)/nb_simple.c \
          $(NETBLOCKS)/runtime/nb_runtime.c $(NETBLOCKS)/runtime/nb_timer.c
# IDからMACへの変換だけをアプリ側の関数に差し替える。
LINK_FLAGS := -Wl,--wrap=nb__routing_table_lookup_from_global

.PHONY: all static
all: $(OUTPUT)/sender $(OUTPUT)/receiver

# 外部のベースイメージを使わずに動かせるよう、libcを静的リンクする。
static: $(OUTPUT)/sender-static $(OUTPUT)/receiver-static

# 生成済みのプロトコルを sender / receiver の両方にリンクする。
$(OUTPUT)/%: %.c network.h $(COMMON) $(GENERATED)/gen_headers.h $(GENERATED)/metadata.h
	$(CC) $(CFLAGS) $(INCLUDES) $< $(COMMON) $(LINK_FLAGS) -o $@

$(OUTPUT)/%-static: %.c network.h $(COMMON) $(GENERATED)/gen_headers.h $(GENERATED)/metadata.h
	$(CC) -static $(CFLAGS) $(INCLUDES) $< $(COMMON) $(LINK_FLAGS) -o $@

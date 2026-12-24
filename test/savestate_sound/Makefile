# A frame rolled back with a savestate must not change the sound.
#    make check
CORE_DIR := ../..
include $(CORE_DIR)/Makefile.common

TARGET := savestate_sound_test
CFLAGS += -O1 -g -Wall -Wno-unused -Wno-strict-aliasing -fno-strict-aliasing \
   -fsigned-char -D__LIBRETRO__ $(INCFLAGS)

ifneq ($(SANITIZER),)
   CFLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif

all: $(TARGET)

$(TARGET): savestate_sound_test.c $(SOURCES_C)
	$(CC) $(CFLAGS) -o $@ savestate_sound_test.c $(SOURCES_C) $(LDFLAGS) -lm

check: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET) $(TARGET).exe

.PHONY: all check clean

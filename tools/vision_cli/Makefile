# Mac build of the board's vision code (firmware/Common/vision) + test program.
# Usage: make -C tools/vision_cli        (needs the generated cascade_frontalface.c)
VISION := ../../firmware/Common/vision
CC     ?= cc
CFLAGS := -std=c99 -O2 -ffp-contract=off -Wall -Wextra -Wno-unused-parameter -I$(VISION)
SRC    := vision_cli.c $(VISION)/equalize.c $(VISION)/integral.c $(VISION)/resize.c \
          $(VISION)/haar_detect.c $(VISION)/crop.c $(VISION)/cascade_frontalface.c

vision_cli: $(SRC) $(VISION)/vision.h
	$(CC) $(CFLAGS) -o $@ $(SRC) -lm

clean:
	rm -f vision_cli

.PHONY: clean

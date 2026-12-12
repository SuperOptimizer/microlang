# microlang: ml, a front end of mcc's. Built from microc's sources (MICROC: a checkout of SuperOptimizer/microc with
# mcc built in it, `make` there) and ours: mcc's IR, optimiser, code generators and object writer are linked in,
# and mcc itself links what ml makes.
MICROC ?= ../microc
CC = cc
CFLAGS = -std=c89 -pedantic -Wall -Wextra -Werror -O2 -g
MCCFLAGS = -std=c89 -O2 -ffast-math -w

MCC_SRC = $(filter-out $(MICROC)/src/main.c,$(wildcard $(MICROC)/src/*.c))
MCC_OBJ = $(patsubst $(MICROC)/src/%.c,build/mcc/%.o,$(MCC_SRC))
SRC = $(wildcard src/*.c)
ML = build/ml

all: $(ML)

$(ML): $(SRC) src/ml.h $(MCC_OBJ)
	@[ -d "$(MICROC)/src" ] || { echo "MICROC=$(MICROC): no microc checkout there (make MICROC=path)"; exit 2; }
	$(CC) $(CFLAGS) -I$(MICROC)/src -DML_MCC='"$(abspath $(MICROC))/build/stage0/mcc"' -DML_LIB='"$(abspath lib)"' -o $@ $(SRC) $(MCC_OBJ)

build/mcc/%.o: $(MICROC)/src/%.c $(wildcard $(MICROC)/src/*.h)
	@mkdir -p build/mcc
	$(CC) $(MCCFLAGS) -c $< -o $@

test: $(ML)
	@sh tests/run.sh $(ML)

clean:
	rm -rf build

.PHONY: all test clean

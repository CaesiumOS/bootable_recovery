CXXFLAGS += -std=c++11 -O3 -Wall -Werror -iquote..
LDLIBS += -lbz2 -lz

.PHONY: all clean

all: imgdiff libimgpatch.a

clean:
	rm -f *.o imgdiff libimgpatch.a

imgdiff: imgdiff.o bsdiff.o utils.o

libimgpatch.a: LDLIBS += -lmincrypt
libimgpatch.a: imgpatch.o bspatch.o utils.o
	${AR} rcs $@ $^

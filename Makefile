CC ?= cc
CFLAGS ?= -O2 -g
CPPFLAGS += -DFRED -DDATE=\"fredvice\" -D_DEFAULT_SOURCE
COMMON_CFLAGS = -std=gnu89 -fcommon -Wno-implicit-int -Wno-implicit-function-declaration -Wno-return-type -Wno-incompatible-pointer-types -Wno-int-conversion
LDLIBS += -lncurses

FRED_OBJS = griddle.o fmain.o flexer.o build.o cv.o fexpr.o fexec.o \
	debug.o fred.o fred2.o fscreen.o vice_fastlink.o reno_loader.o

.PHONY: all clean

all: fredvice reno_probe

fredvice: $(FRED_OBJS)
	$(CC) $(CFLAGS) $(COMMON_CFLAGS) -o $@ $(FRED_OBJS) $(LDLIBS)

reno_probe: reno_probe.o reno_loader.o vice_fastlink.o
	$(CC) $(CFLAGS) $(COMMON_CFLAGS) -o $@ reno_probe.o reno_loader.o vice_fastlink.o

%.o: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(COMMON_CFLAGS) -c $< -o $@

fmain.o: main.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(COMMON_CFLAGS) -c main.c -o $@

flexer.o: lexer.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(COMMON_CFLAGS) -c lexer.c -o $@

fexpr.o: expr.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(COMMON_CFLAGS) -c expr.c -o $@

fexec.o: exec.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(COMMON_CFLAGS) -c exec.c -o $@

clean:
	$(RM) *.o fredvice reno_probe

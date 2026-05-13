#ifndef VICE_FASTLINK_H
#define VICE_FASTLINK_H

#include "griddleDefs.h"

int Init(int card, int port);
void Finish(void);
void down(byte *buf, word len, word addr);
void up(byte *buf, word len, word addr);
void Cont(void);
int vice_load_a65(const char *path, word *entry_out);
int fred_load_reno(const char *path);
void vice_begin_batch(void);
void vice_end_batch(void);
int vice_goto(word addr);
int vice_load_prg(const char *path);

#endif

#pragma once
#include <stdbool.h>
#include <stdint.h>

bool stream_open(int remote, uint32_t node, int width, int height);
void stream_close(void);
int stream_fd(void);
bool stream_dispatch(void);
void stream_size(int *width, int *height);

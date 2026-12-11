#pragma once
#include <fcntl.h>
typedef int oflag_t;
#ifndef O_AT_END
#define O_AT_END O_APPEND
#endif
#define O_READ O_RDONLY
#define O_WRITE O_WRONLY
#define FILE_READ O_RDONLY
#define FILE_WRITE (O_RDWR | O_CREAT | O_APPEND)

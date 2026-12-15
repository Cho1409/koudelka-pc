#pragma once

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#define _mkdir(path) mkdir(path, 0777)
#endif

int bg_command(int argc, char **argv);

#pragma once

// Stands in for the game's precompiled header with the few names ArchiveMapping.cpp uses.
#include <cstdlib>
#include <windows.h>

typedef char Char;
typedef int Int;
typedef int Bool;
typedef unsigned int UnsignedInt;
typedef unsigned __int64 UnsignedInt64;

#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))

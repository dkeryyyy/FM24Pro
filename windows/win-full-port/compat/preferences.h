#pragma once
#include <stdbool.h>
#include <stddef.h>
enum { XML_CAP=65536, PATH_CAP=4096 };
bool pref_path(const void *,size_t,bool,char [PATH_CAP]);

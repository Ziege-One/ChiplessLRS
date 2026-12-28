#pragma once
#include <stdbool.h>

bool burst_version_command(const char *line);
/* The first 7 digits of the revision. */
void burst_version_short(char revision[8]);

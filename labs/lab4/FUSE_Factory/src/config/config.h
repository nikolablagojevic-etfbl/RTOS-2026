#ifndef CONFIG_H
#define CONFIG_H

#include "model/plant.h"

int config_load(Plant *plant, char *error, int error_size);

int is_valid_name(const char *name);

#endif

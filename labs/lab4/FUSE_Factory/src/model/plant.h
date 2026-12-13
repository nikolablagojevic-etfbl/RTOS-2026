#ifndef PLANT_H
#define PLANT_H

#include <pthread.h>

#include "model/catalog.h"
#include "model/controller.h"

typedef struct {
    char name[MAX_NAME];
    char config_dir[MAX_PATH];
    Catalog catalog;
    Controller *root;
    Role role;
    pthread_mutex_t lock;
} Plant;

int plant_init(Plant *plant, const char *config_dir, Role role);
void plant_free(Plant *plant);

void plant_print(Plant *plant);

#endif

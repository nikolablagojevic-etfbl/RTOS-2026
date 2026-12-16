#ifndef PATH_H
#define PATH_H

#include "model/plant.h"

typedef enum {
    NODE_NONE,
    NODE_ROOT,
    NODE_CONTROLLER,
    NODE_PARAM,
    NODE_STATE
} NodeType;

typedef struct {
    NodeType type;
    Controller *controller;
    Param *param;
} Node;

Node resolve_path(Plant *plant, const char *path);

int split_path(const char *path, char *parent, char *name);

#endif

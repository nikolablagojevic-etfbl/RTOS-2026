#ifndef CONTROLLER_H
#define CONTROLLER_H

#include "model/catalog.h"

#define MAX_PARAMS 32
#define MAX_CHILDREN 32

typedef struct {
    ParamDef *def;
    Value value;
} Param;

typedef struct Controller {
    char id[MAX_NAME];
    char config_file[MAX_PATH];
    State state;

    Param params[MAX_PARAMS];
    int param_count;

    struct Controller *parent;
    struct Controller *children[MAX_CHILDREN];
    int child_count;
} Controller;

Controller *controller_new(const char *id, const char *config_file);

void controller_free(Controller *c);

int controller_add_child(Controller *parent, Controller *child);
Controller *controller_find_child(Controller *c, const char *id);
int controller_remove_child(Controller *parent, Controller *child);

Param *controller_find_param(Controller *c, const char *name);
int controller_add_param(Controller *c, ParamDef *def);
int controller_remove_param(Controller *c, const char *name);

void controller_update_state(Controller *c);

int controller_command(Controller *c, const char *cmd);

#endif

#ifndef CATALOG_H
#define CATALOG_H

#include "model/types.h"

#define MAX_CATALOG 32

typedef struct {
    char name[MAX_NAME];
    int id;
    ParamType type;
    Value default_value;
    int writeable;
    Role read_role;
    Role write_role;
} ParamDef;

typedef struct {
    ParamDef params[MAX_CATALOG];
    int count;
} Catalog;

int catalog_add(Catalog *catalog, ParamDef *def);

ParamDef *catalog_find(Catalog *catalog, const char *name);

int can_read(ParamDef *def, Role role);
int can_write(ParamDef *def, Role role);

#endif

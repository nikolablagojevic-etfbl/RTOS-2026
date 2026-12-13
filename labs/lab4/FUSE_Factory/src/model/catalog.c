#include <string.h>

#include "model/catalog.h"

int catalog_add(Catalog *catalog, ParamDef *def)
{
    if (catalog->count >= MAX_CATALOG)
        return -1;
    if (catalog_find(catalog, def->name) != NULL)
        return -1;

    catalog->params[catalog->count] = *def;
    catalog->count++;
    return 0;
}

ParamDef *catalog_find(Catalog *catalog, const char *name)
{
    int i;
    for (i = 0; i < catalog->count; i++) {
        if (strcmp(catalog->params[i].name, name) == 0)
            return &catalog->params[i];
    }
    return NULL;
}

int can_read(ParamDef *def, Role role)
{
    return role >= def->read_role;
}

int can_write(ParamDef *def, Role role)
{

    if (!def->writeable)
        return 0;
    return role >= def->write_role;
}

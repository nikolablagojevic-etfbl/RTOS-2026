#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "model/plant.h"

int plant_init(Plant *plant, const char *config_dir, Role role)
{
    char full_path[PATH_MAX];

    memset(plant, 0, sizeof(Plant));

    if (realpath(config_dir, full_path) == NULL)
        return -1;
    strncpy(plant->config_dir, full_path, MAX_PATH - 1);

    plant->role = role;
    plant->catalog.count = 0;

    plant->root = controller_new("/", NULL);
    if (plant->root == NULL)
        return -1;

    pthread_mutex_init(&plant->lock, NULL);
    return 0;
}

void plant_free(Plant *plant)
{
    controller_free(plant->root);
    plant->root = NULL;
    pthread_mutex_destroy(&plant->lock);
}

static void print_controller(Controller *c, int depth)
{
    int i, j;
    char value[64];

    for (j = 0; j < depth; j++)
        printf("    ");
    printf("%s/  [%s]\n", c->id, state_to_string(c->state));

    for (i = 0; i < c->param_count; i++) {
        format_value(c->params[i].def->type, c->params[i].value, value, sizeof(value));
        value[strlen(value) - 1] = '\0';
        for (j = 0; j < depth + 1; j++)
            printf("    ");
        printf("%s = %s\n", c->params[i].def->name, value);
    }

    for (i = 0; i < c->child_count; i++)
        print_controller(c->children[i], depth + 1);
}

void plant_print(Plant *plant)
{
    int i;
    printf("plant \"%s\", %d parameters in catalog, role %s\n",
           plant->name, plant->catalog.count, role_to_string(plant->role));
    for (i = 0; i < plant->root->child_count; i++)
        print_controller(plant->root->children[i], 0);
}

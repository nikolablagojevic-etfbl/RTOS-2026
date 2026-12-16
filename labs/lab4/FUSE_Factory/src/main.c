#include <stdio.h>
#include <string.h>

#include "config/config.h"
#include "fs/fs_ops.h"
#include "model/plant.h"

static void remove_args(int *argc, char *argv[], int index, int count)
{
    int i;
    for (i = index; i + count <= *argc; i++)
        argv[i] = argv[i + count];
    *argc -= count;
}

static int parse_role(int *argc, char *argv[], Role *role)
{
    int i;

    for (i = 1; i < *argc; i++) {
        if (strcmp(argv[i], "--role") == 0) {
            if (i + 1 >= *argc) {
                fprintf(stderr, "Error: --role needs a value (other, user or admin)\n");
                return -1;
            }
            if (string_to_role(argv[i + 1], role) != 0) {
                fprintf(stderr, "Error: unknown role \"%s\" (use other, user or admin)\n", argv[i + 1]);
                return -1;
            }
            remove_args(argc, argv, i, 2);
            return 0;
        }
        if (strncmp(argv[i], "--role=", 7) == 0) {
            if (string_to_role(argv[i] + 7, role) != 0) {
                fprintf(stderr, "Error: unknown role \"%s\" (use other, user or admin)\n", argv[i] + 7);
                return -1;
            }
            remove_args(argc, argv, i, 1);
            return 0;
        }
    }
    return 0;
}

int main(int argc, char *argv[])
{
    Plant plant;
    char error[512];
    int ret;
    Role role = ROLE_ADMIN;

    if (parse_role(&argc, argv, &role) != 0) {
        fprintf(stderr, "Usage: %s [--role=other|user|admin] [FUSE options] mountpoint\n", argv[0]);
        return 1;
    }

    if (plant_init(&plant, "config", role) != 0) {
        fprintf(stderr, "Error: config folder \"config\" not found (run from the project folder)\n");
        return 1;
    }

    if (config_load(&plant, error, sizeof(error)) != 0) {
        printf("Error in configuration: %s\n", error);
        plant_free(&plant);
        return 1;
    }
    plant_print(&plant);
    fflush(stdout);

    ret = fuse_main(argc, argv, &fs_operations, &plant);

    plant_free(&plant);
    return ret;
}

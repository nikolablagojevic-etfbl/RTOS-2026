#include <stdio.h>

#include "config/config.h"
#include "fs/fs_ops.h"
#include "model/plant.h"

int main(int argc, char *argv[])
{
    Plant plant;
    char error[512];
    int ret;

    if (plant_init(&plant, "config", ROLE_ADMIN) != 0) {
        printf("Error: config folder \"config\" not found (run from the project folder)\n");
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

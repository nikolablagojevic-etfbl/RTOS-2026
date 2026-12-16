#include <pthread.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "sim/sim.h"

static pthread_t sim_thread;
static int sim_running = 0;

static float random_between(float min, float max)
{
    return min + (max - min) * ((float) rand() / RAND_MAX);
}

void sim_step(Controller *c)
{
    Param *temp = controller_find_param(c, "temperature");
    Param *vel = controller_find_param(c, "velocity");
    Param *acc = controller_find_param(c, "acceleration");

    if (temp != NULL)
        temp->value.f += random_between(-0.5f, 0.5f);

    if (vel != NULL) {
        vel->value.f += random_between(-2.0f, 2.0f);
        if (vel->value.f < 0.0f)
            vel->value.f = 0.0f;
    }

    if (acc != NULL) {
        acc->value.f += random_between(-0.5f, 0.5f);
        if (acc->value.f < 0.0f)
            acc->value.f = 0.0f;
    }
}

static void update_tree(Controller *c)
{
    int i;

    if (c->state == STATE_RUNNING)
        sim_step(c);

    for (i = 0; i < c->child_count; i++)
        update_tree(c->children[i]);
}

static void *sim_loop(void *arg)
{
    Plant *plant = (Plant *) arg;

    while (1) {
        usleep(500000);

        pthread_mutex_lock(&plant->lock);
        if (sim_running == 0) {
            pthread_mutex_unlock(&plant->lock);
            break;
        }
        update_tree(plant->root);
        pthread_mutex_unlock(&plant->lock);
    }
    return NULL;
}

int sim_start(Plant *plant)
{
    srand(time(NULL));
    sim_running = 1;
    if (pthread_create(&sim_thread, NULL, sim_loop, plant) != 0) {
        sim_running = 0;
        return -1;
    }
    return 0;
}

void sim_stop(Plant *plant)
{
    pthread_mutex_lock(&plant->lock);
    if (sim_running == 0) {
        pthread_mutex_unlock(&plant->lock);
        return;
    }
    sim_running = 0;
    pthread_mutex_unlock(&plant->lock);

    pthread_join(sim_thread, NULL);
}

#include <stdlib.h>
#include <string.h>

#include "model/controller.h"

Controller *controller_new(const char *id, const char *config_file)
{
    Controller *c = malloc(sizeof(Controller));
    if (c == NULL)
        return NULL;

    memset(c, 0, sizeof(Controller));
    strncpy(c->id, id, MAX_NAME - 1);
    if (config_file != NULL)
        strncpy(c->config_file, config_file, MAX_PATH - 1);
    c->state = STATE_INVALID;
    c->param_count = 0;
    c->child_count = 0;
    c->parent = NULL;
    return c;
}

void controller_free(Controller *c)
{
    int i;
    if (c == NULL)
        return;
    for (i = 0; i < c->child_count; i++)
        controller_free(c->children[i]);
    free(c);
}

int controller_add_child(Controller *parent, Controller *child)
{
    if (parent->child_count >= MAX_CHILDREN)
        return -1;
    parent->children[parent->child_count] = child;
    parent->child_count++;
    child->parent = parent;
    return 0;
}

Controller *controller_find_child(Controller *c, const char *id)
{
    int i;
    for (i = 0; i < c->child_count; i++) {
        if (strcmp(c->children[i]->id, id) == 0)
            return c->children[i];
    }
    return NULL;
}

int controller_remove_child(Controller *parent, Controller *child)
{
    int i, j;
    for (i = 0; i < parent->child_count; i++) {
        if (parent->children[i] == child) {
            for (j = i; j < parent->child_count - 1; j++)
                parent->children[j] = parent->children[j + 1];
            parent->child_count--;
            child->parent = NULL;
            return 0;
        }
    }
    return -1;
}

Param *controller_find_param(Controller *c, const char *name)
{
    int i;
    for (i = 0; i < c->param_count; i++) {
        if (strcmp(c->params[i].def->name, name) == 0)
            return &c->params[i];
    }
    return NULL;
}

int controller_add_param(Controller *c, ParamDef *def)
{
    if (c->param_count >= MAX_PARAMS)
        return -1;
    if (controller_find_param(c, def->name) != NULL)
        return -1;

    c->params[c->param_count].def = def;
    c->params[c->param_count].value = def->default_value;
    c->param_count++;
    controller_update_state(c);
    return 0;
}

int controller_remove_param(Controller *c, const char *name)
{
    int i, j;
    for (i = 0; i < c->param_count; i++) {
        if (strcmp(c->params[i].def->name, name) == 0) {
            for (j = i; j < c->param_count - 1; j++)
                c->params[j] = c->params[j + 1];
            c->param_count--;
            controller_update_state(c);
            return 0;
        }
    }
    return -1;
}

void controller_update_state(Controller *c)
{
    if (c->state == STATE_RUNNING)
        return;

    if (c->param_count == 0)
        c->state = STATE_INVALID;
    else if (controller_find_param(c, "temperature") != NULL &&
             controller_find_param(c, "velocity") != NULL &&
             controller_find_param(c, "acceleration") != NULL)
        c->state = STATE_READY;
    else
        c->state = STATE_VALID;
}

static void set_zero(Controller *c, const char *name)
{
    Param *p = controller_find_param(c, name);
    if (p != NULL) {
        p->value.f = 0.0f;
        p->value.i = 0;
    }
}

int controller_command(Controller *c, const char *cmd)
{
    if (strcmp(cmd, "run") == 0 || strcmp(cmd, "run\n") == 0) {
        if (c->state != STATE_READY)
            return -1;
        c->state = STATE_RUNNING;
        return 0;
    }

    if (strcmp(cmd, "stop") == 0 || strcmp(cmd, "stop\n") == 0) {
        if (c->state != STATE_RUNNING)
            return -1;
        set_zero(c, "velocity");
        set_zero(c, "acceleration");
        c->state = STATE_READY;
        controller_update_state(c);
        return 0;
    }

    return -1;
}

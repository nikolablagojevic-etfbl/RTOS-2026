#include <string.h>

#include "fs/path.h"

Node resolve_path(Plant *plant, const char *path)
{
    Node node;
    char copy[MAX_PATH];
    char *name, *next, *save;
    Controller *c = plant->root;
    Controller *child;

    node.type = NODE_NONE;
    node.controller = NULL;
    node.param = NULL;

    if (strlen(path) >= sizeof(copy))
        return node;
    strcpy(copy, path);

    name = strtok_r(copy, "/", &save);
    while (name != NULL) {
        next = strtok_r(NULL, "/", &save);

        child = controller_find_child(c, name);
        if (child != NULL) {
            c = child;
            name = next;
            continue;
        }

        if (next != NULL)
            return node;

        if (c == plant->root)
            return node;

        if (strcmp(name, "state") == 0) {
            node.type = NODE_STATE;
            node.controller = c;
            return node;
        }

        node.param = controller_find_param(c, name);
        if (node.param != NULL) {
            node.type = NODE_PARAM;
            node.controller = c;
        }
        return node;
    }

    node.controller = c;
    if (c == plant->root)
        node.type = NODE_ROOT;
    else
        node.type = NODE_CONTROLLER;
    return node;
}

int split_path(const char *path, char *parent, char *name)
{
    const char *last = strrchr(path, '/');
    int parent_len;

    if (last == NULL || strlen(last + 1) >= MAX_NAME)
        return -1;

    parent_len = last - path;
    if (parent_len >= MAX_PATH)
        return -1;

    if (parent_len == 0) {
        strcpy(parent, "/");
    } else {
        strncpy(parent, path, parent_len);
        parent[parent_len] = '\0';
    }
    strcpy(name, last + 1);
    return 0;
}

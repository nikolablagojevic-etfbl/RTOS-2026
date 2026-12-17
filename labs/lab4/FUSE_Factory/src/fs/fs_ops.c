#include "fs/fs_ops.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "config/config.h"
#include "fs/path.h"
#include "sim/sim.h"
#include "model/plant.h"

static time_t mount_time;

static Plant *get_plant(void)
{
    return (Plant *) fuse_get_context()->private_data;
}

static void *fs_init(struct fuse_conn_info *conn, struct fuse_config *cfg)
{
    (void) conn; (void) cfg;
    mount_time = time(NULL);
    if (sim_start(get_plant()) != 0)
        fprintf(stderr, "Error: could not start the simulation thread\n");
    return get_plant();
}

static void fs_destroy(void *private_data)
{
    sim_stop((Plant *) private_data);
}

static int fs_getattr(const char *path, struct stat *st,
                      struct fuse_file_info *fi)
{
    Plant *plant = get_plant();
    Node node;
    int result = 0;

    (void) fi;
    memset(st, 0, sizeof(*st));
    st->st_uid   = getuid();
    st->st_gid   = getgid();
    st->st_atime = mount_time;
    st->st_mtime = mount_time;
    st->st_ctime = mount_time;

    pthread_mutex_lock(&plant->lock);
    node = resolve_path(plant, path);

    if (node.type == NODE_ROOT || node.type == NODE_CONTROLLER) {
        st->st_mode  = S_IFDIR | 0755; // pravo pristupa za direktorijum
        st->st_nlink = 2 + node.controller->child_count;
    } else if (node.type == NODE_PARAM) {
        if (node.param->def->writeable)
            st->st_mode = S_IFREG | 0644; //pravo pristupa za fajl u koji mozemo pisati
        else
            st->st_mode = S_IFREG | 0444; //pravo pristupa za fajl u koji ne mozemo pisati
        st->st_nlink = 1;
        st->st_size = type_size(node.param->def->type);
    } else if (node.type == NODE_STATE) {
        st->st_mode  = S_IFREG | 0644;
        st->st_nlink = 1;
        st->st_size  = strlen(state_to_string(node.controller->state)) + 1;
    } else {
        result = -ENOENT;
    }

    pthread_mutex_unlock(&plant->lock);
    return result;
}

static int fs_readdir(const char *path, void *buf, fuse_fill_dir_t filler,
                      off_t offset, struct fuse_file_info *fi,
                      enum fuse_readdir_flags flags)
{
    Plant *plant = get_plant();
    Node node;
    Controller *c;
    int i;

    (void) offset; (void) fi; (void) flags;

    pthread_mutex_lock(&plant->lock);
    node = resolve_path(plant, path);

    if (node.type != NODE_ROOT && node.type != NODE_CONTROLLER) {
        pthread_mutex_unlock(&plant->lock);
        return -ENOENT;
    }
    c = node.controller;

    filler(buf, ".",  NULL, 0, 0);
    filler(buf, "..", NULL, 0, 0);

    for (i = 0; i < c->child_count; i++)
        filler(buf, c->children[i]->id, NULL, 0, 0);

    if (node.type == NODE_CONTROLLER) {
        filler(buf, "state", NULL, 0, 0);
        for (i = 0; i < c->param_count; i++)
            filler(buf, c->params[i].def->name, NULL, 0, 0);
    }

    pthread_mutex_unlock(&plant->lock);
    return 0;
}

static int check_access(Plant *plant, Node node, int flags)
{
    int mode = flags & O_ACCMODE;

    if (node.type == NODE_PARAM) {
        if (mode != O_WRONLY && !can_read(node.param->def, plant->role))
            return -EACCES;
        if (mode != O_RDONLY && !can_write(node.param->def, plant->role))
            return -EACCES;
    }
    return 0;
}

static int fs_open(const char *path, struct fuse_file_info *fi)
{
    Plant *plant = get_plant();
    Node node;
    int result;

    pthread_mutex_lock(&plant->lock);
    node = resolve_path(plant, path);

    if (node.type == NODE_NONE)
        result = -ENOENT;
    else if (node.type == NODE_ROOT || node.type == NODE_CONTROLLER)
        result = -EISDIR;
    else
        result = check_access(plant, node, fi->flags);

    pthread_mutex_unlock(&plant->lock);

    if (result == 0)
        fi->direct_io = 1;
    return result;
}

static int fs_read(const char *path, char *buf, size_t size, off_t offset,
                   struct fuse_file_info *fi)
{
    Plant *plant = get_plant();
    Node node;
    char text[64];
    int len;

    (void) fi;

    pthread_mutex_lock(&plant->lock);
    node = resolve_path(plant, path);

    if (node.type == NODE_PARAM) {
        format_value(node.param->def->type, node.param->value, text, sizeof(text));
    } else if (node.type == NODE_STATE) {
        snprintf(text, sizeof(text), "%s\n", state_to_string(node.controller->state));
    } else {
        pthread_mutex_unlock(&plant->lock);
        return -ENOENT;
    }

    pthread_mutex_unlock(&plant->lock);

    len = strlen(text);
    if (offset >= len)
        return 0;
    if (size > (size_t) (len - offset))
        size = len - offset;
    memcpy(buf, text + offset, size);
    return size;
}

static int fs_write(const char *path, const char *buf, size_t size,
                    off_t offset, struct fuse_file_info *fi)
{
    Plant *plant = get_plant();
    Node node;
    char text[64];
    Value value;
    int result;

    (void) fi;

    if (offset != 0)
        return -EINVAL;
    if (size >= sizeof(text))
        return -EINVAL;
    memcpy(text, buf, size);
    text[size] = '\0';

    pthread_mutex_lock(&plant->lock);
    node = resolve_path(plant, path);

    if (node.type == NODE_NONE) {
        result = -ENOENT;
    } else if (node.type == NODE_ROOT || node.type == NODE_CONTROLLER) {
        result = -EISDIR;
    } else if (node.type == NODE_STATE) {
        if (controller_command(node.controller, text) == 0)
            result = size;
        else
            result = -EINVAL;
    } else {
        result = check_access(plant, node, O_WRONLY);
        if (result == 0 && parse_value(node.param->def->type, text, &value) != 0)
            result = -EINVAL;
        if (result == 0) {
            node.param->value = value;
            result = size;
        }
    }

    pthread_mutex_unlock(&plant->lock);
    return result;
}

static int fs_truncate(const char *path, off_t size, struct fuse_file_info *fi)
{
    Plant *plant = get_plant();
    Node node;
    int result;

    (void) fi;

    pthread_mutex_lock(&plant->lock);
    node = resolve_path(plant, path);

    if (node.type == NODE_NONE)
        result = -ENOENT;
    else if (node.type == NODE_ROOT || node.type == NODE_CONTROLLER)
        result = -EISDIR;
    else
        result = check_access(plant, node, O_WRONLY);

    pthread_mutex_unlock(&plant->lock);

    if (result == 0 && size != 0)
        result = -EINVAL;
    return result;
}

static int is_required(const char *name)
{
    return strcmp(name, "temperature") == 0 ||
           strcmp(name, "velocity") == 0 ||
           strcmp(name, "acceleration") == 0;
}

static int name_taken(Controller *c, const char *name)
{
    return strcmp(name, "state") == 0 ||
           controller_find_child(c, name) != NULL ||
           controller_find_param(c, name) != NULL;
}

static int fs_mkdir(const char *path, mode_t mode)
{
    Plant *plant = get_plant();
    char parent_path[MAX_PATH];
    char name[MAX_NAME];
    Node parent;
    Controller *c;
    int result = 0;

    (void) mode;

    if (split_path(path, parent_path, name) != 0)
        return -ENAMETOOLONG;

    pthread_mutex_lock(&plant->lock);
    parent = resolve_path(plant, parent_path);

    if (plant->role != ROLE_ADMIN) {
        result = -EACCES;
    } else if (parent.type == NODE_NONE) {
        result = -ENOENT;
    } else if (parent.type != NODE_ROOT && parent.type != NODE_CONTROLLER) {
        result = -ENOTDIR;
    } else if (name_taken(parent.controller, name)) {
        result = -EEXIST;
    } else if (!is_valid_name(name)) {
        result = -EINVAL;
    } else {
        c = controller_new(name, NULL);
        if (c == NULL) {
            result = -ENOMEM;
        } else if (controller_add_child(parent.controller, c) != 0) {
            controller_free(c);
            result = -ENOSPC;
        }
    }

    pthread_mutex_unlock(&plant->lock);
    return result;
}

static int fs_rmdir(const char *path)
{
    Plant *plant = get_plant();
    Node node;
    int result = 0;

    pthread_mutex_lock(&plant->lock);
    node = resolve_path(plant, path);

    if (plant->role != ROLE_ADMIN) {
        result = -EACCES;
    } else if (node.type == NODE_NONE) {
        result = -ENOENT;
    } else if (node.type == NODE_ROOT) {
        result = -EBUSY;
    } else if (node.type != NODE_CONTROLLER) {
        result = -ENOTDIR;
    } else if (node.controller->state == STATE_RUNNING) {
        result = -EBUSY;
    } else if (node.controller->child_count > 0 || node.controller->param_count > 0) {
        result = -ENOTEMPTY;
    } else {
        controller_remove_child(node.controller->parent, node.controller);
        controller_free(node.controller);
    }

    pthread_mutex_unlock(&plant->lock);
    return result;
}

//touch
static int fs_create(const char *path, mode_t mode, struct fuse_file_info *fi)
{
    Plant *plant = get_plant();
    char parent_path[MAX_PATH];
    char name[MAX_NAME];
    Node parent;
    ParamDef *def;
    int result = 0;

    (void) mode;

    if (split_path(path, parent_path, name) != 0)
        return -ENAMETOOLONG;

    pthread_mutex_lock(&plant->lock);
    parent = resolve_path(plant, parent_path);
    def = catalog_find(&plant->catalog, name);

    if (plant->role != ROLE_ADMIN) {
        result = -EACCES;
    } else if (parent.type == NODE_NONE) {
        result = -ENOENT;
    } else if (parent.type == NODE_ROOT) {
        result = -EPERM;
    } else if (parent.type != NODE_CONTROLLER) {
        result = -ENOTDIR;
    } else if (name_taken(parent.controller, name)) {
        result = -EEXIST;
    } else if (def == NULL) {
        result = -EINVAL;
    } else if (controller_add_param(parent.controller, def) != 0) {
        result = -ENOSPC;
    }

    pthread_mutex_unlock(&plant->lock);

    if (result == 0)
        fi->direct_io = 1;
    return result;
}

//rm
static int fs_unlink(const char *path)
{
    Plant *plant = get_plant();
    Node node;
    int result = 0;

    pthread_mutex_lock(&plant->lock);
    node = resolve_path(plant, path);

    if (plant->role != ROLE_ADMIN) {
        result = -EACCES;
    } else if (node.type == NODE_NONE) {
        result = -ENOENT;
    } else if (node.type == NODE_ROOT || node.type == NODE_CONTROLLER) {
        result = -EISDIR;
    } else if (node.type == NODE_STATE) {
        result = -EPERM;
    } else if (node.controller->state == STATE_RUNNING &&
               is_required(node.param->def->name)) {
        result = -EBUSY;
    } else {
        controller_remove_param(node.controller, node.param->def->name);
    }

    pthread_mutex_unlock(&plant->lock);
    return result;
}

//promjena vremena pri novom touch
static int fs_utimens(const char *path, const struct timespec tv[2],
                      struct fuse_file_info *fi)
{
    Plant *plant = get_plant();
    Node node;

    (void) tv; (void) fi;

    pthread_mutex_lock(&plant->lock);
    node = resolve_path(plant, path);
    pthread_mutex_unlock(&plant->lock);

    if (node.type == NODE_NONE)
        return -ENOENT;
    return 0;
}

//fakticki nema nikakve funkcije sem da odbije chmod
static int fs_chmod(const char *path, mode_t mode, struct fuse_file_info *fi)
{
    Plant *plant = get_plant();
    Node node;

    (void) mode; (void) fi;

    pthread_mutex_lock(&plant->lock);
    node = resolve_path(plant, path);
    pthread_mutex_unlock(&plant->lock);

    if (node.type == NODE_NONE)
        return -ENOENT;
    return -EPERM;
}

//fakticki nema nikakve funkcije sem da odbije chown
static int fs_chown(const char *path, uid_t uid, gid_t gid,
                    struct fuse_file_info *fi)
{
    Plant *plant = get_plant();
    Node node;

    (void) uid; (void) gid; (void) fi;

    pthread_mutex_lock(&plant->lock);
    node = resolve_path(plant, path);
    pthread_mutex_unlock(&plant->lock);

    if (node.type == NODE_NONE)
        return -ENOENT;
    return -EPERM;
}

const struct fuse_operations fs_operations = {
    .init     = fs_init,
    .destroy  = fs_destroy,
    .getattr  = fs_getattr,
    .readdir  = fs_readdir,
    .open     = fs_open,
    .read     = fs_read,
    .write    = fs_write,
    .truncate = fs_truncate,
    .mkdir    = fs_mkdir,
    .rmdir    = fs_rmdir,
    .create   = fs_create,
    .unlink   = fs_unlink,
    .utimens  = fs_utimens,
    .chmod    = fs_chmod,
    .chown    = fs_chown,
};

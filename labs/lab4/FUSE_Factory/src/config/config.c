#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config/config.h"
#include "xml/xml_parser.h"

int is_valid_name(const char *name)
{
    if (name == NULL || name[0] == '\0')
        return 0;
    if (strlen(name) >= MAX_NAME)
        return 0;
    if (strchr(name, '/') != NULL)
        return 0;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
        return 0;
    if (strcmp(name, "state") == 0)
        return 0;
    return 1;
}

//pravi putanju

static void make_path(Plant *plant, const char *file, char *out, int size)
{
    snprintf(out, size, "%s/%s", plant->config_dir, file);
}

//rekurzivna funkcija koja pretrazije stablo rekurzivno

static Controller *find_anywhere(Controller *c, const char *id)
{
    int i;
    Controller *found;

    if (strcmp(c->id, id) == 0)
        return c;
    for (i = 0; i < c->child_count; i++) {
        found = find_anywhere(c->children[i], id);
        if (found != NULL)
            return found;
    }
    return NULL;
}

//ova funkcija ucitava prava pisanja i citanja iz kataloga parametara

static int load_access(XmlNode *access, ParamDef *def, const char *file,
                       char *error, int error_size)
{
    int i;
    XmlNode *rule;
    const char *role;
    Role r;

    for (i = 0; i < access->child_count; i++) {
        rule = access->children[i];

        if (strcmp(rule->name, "Read") != 0 && strcmp(rule->name, "Write") != 0) {
            snprintf(error, error_size, "%s: line %d: unknown element <%s> in <Access>",
                     file, rule->line, rule->name);
            return -1;
        }

        role = xml_get_attr(rule, "role");
        if (role == NULL || string_to_role(role, &r) != 0) {
            snprintf(error, error_size, "%s: line %d: unknown or missing role \"%s\"",
                     file, rule->line, role ? role : "");
            return -1;
        }

        if (strcmp(rule->name, "Read") == 0)
            def->read_role = r;
        else
            def->write_role = r;
    }
    return 0;
}

static int load_parameter(Plant *plant, XmlNode *node, const char *file,
                          char *error, int error_size)
{
    ParamDef def;
    const char *name, *id, *type, *default_value, *writeable;
    char *end;
    int i;

    if (strcmp(node->name, "Parameter") != 0) {
        snprintf(error, error_size, "%s: line %d: expected <Parameter>, found <%s>",
                 file, node->line, node->name);
        return -1;
    }

    name = xml_get_attr(node, "name");
    id = xml_get_attr(node, "id");
    type = xml_get_attr(node, "type");
    default_value = xml_get_attr(node, "defaultValue");
    writeable = xml_get_attr(node, "writeable");

    if (name == NULL || id == NULL || type == NULL || default_value == NULL || writeable == NULL) {
        snprintf(error, error_size,
                 "%s: line %d: <Parameter> needs name, id, type, defaultValue and writeable",
                 file, node->line);
        return -1;
    }

    memset(&def, 0, sizeof(def));
    def.read_role = ROLE_NOBODY;
    def.write_role = ROLE_NOBODY;

    if (!is_valid_name(name)) {
        snprintf(error, error_size, "%s: line %d: invalid parameter name \"%s\"",
                 file, node->line, name);
        return -1;
    }
    strcpy(def.name, name);

    def.id = strtol(id, &end, 10);
    if (end == id || *end != '\0' || def.id < 0) {
        snprintf(error, error_size, "%s: line %d: invalid id \"%s\"", file, node->line, id);
        return -1;
    }

    if (string_to_type(type, &def.type) != 0) {
        snprintf(error, error_size, "%s: line %d: unknown type \"%s\"", file, node->line, type);
        return -1;
    }

    if (parse_value(def.type, default_value, &def.default_value) != 0) {
        snprintf(error, error_size, "%s: line %d: defaultValue \"%s\" is not a valid %s",
                 file, node->line, default_value, type);
        return -1;
    }

    if (strcmp(writeable, "true") == 0) {
        def.writeable = 1;
    } else if (strcmp(writeable, "false") == 0) {
        def.writeable = 0;
    } else {
        snprintf(error, error_size, "%s: line %d: writeable must be \"true\" or \"false\"",
                 file, node->line);
        return -1;
    }

    for (i = 0; i < node->child_count; i++) {
        if (strcmp(node->children[i]->name, "Access") != 0) {
            snprintf(error, error_size, "%s: line %d: unknown element <%s> in <Parameter>",
                     file, node->children[i]->line, node->children[i]->name);
            return -1;
        }
        if (load_access(node->children[i], &def, file, error, error_size) != 0)
            return -1;
    }

    if (catalog_find(&plant->catalog, def.name) != NULL) {
        snprintf(error, error_size, "%s: line %d: parameter \"%s\" is defined twice",
                 file, node->line, def.name);
        return -1;
    }
    if (catalog_add(&plant->catalog, &def) != 0) {
        snprintf(error, error_size, "%s: too many parameters (max %d)", file, MAX_CATALOG);
        return -1;
    }
    return 0;
}

static int load_catalog(Plant *plant, char *error, int error_size)
{
    const char *file = "parameter-catalog.xml";
    char path[MAX_PATH + 64];
    char xml_error[256];
    XmlNode *root;
    int i;

    make_path(plant, file, path, sizeof(path));
    root = xml_parse_file(path, xml_error, sizeof(xml_error));
    if (root == NULL) {
        snprintf(error, error_size, "%s: %s", file, xml_error);
        return -1;
    }

    if (strcmp(root->name, "ParameterCatalog") != 0) {
        snprintf(error, error_size, "%s: root element must be <ParameterCatalog>", file);
        xml_free(root);
        return -1;
    }

    for (i = 0; i < root->child_count; i++) {
        if (load_parameter(plant, root->children[i], file, error, error_size) != 0) {
            xml_free(root);
            return -1;
        }
    }

    xml_free(root);
    return 0;
}

static int load_controller_file(Plant *plant, Controller *c, char *error, int error_size)
{
    char path[MAX_PATH * 2];
    char xml_error[256];
    XmlNode *root, *ref;
    const char *id, *name;
    ParamDef *def;
    int i;

    make_path(plant, c->config_file, path, sizeof(path));
    root = xml_parse_file(path, xml_error, sizeof(xml_error));
    if (root == NULL) {
        snprintf(error, error_size, "%s: %s", c->config_file, xml_error);
        return -1;
    }

    id = xml_get_attr(root, "id");
    if (strcmp(root->name, "Controller") != 0 || id == NULL || strcmp(id, c->id) != 0) {
        snprintf(error, error_size, "%s: root must be <Controller id=\"%s\">",
                 c->config_file, c->id);
        xml_free(root);
        return -1;
    }

    for (i = 0; i < root->child_count; i++) {
        ref = root->children[i];
        name = xml_get_attr(ref, "name");

        if (strcmp(ref->name, "ParameterRef") != 0 || name == NULL) {
            snprintf(error, error_size, "%s: line %d: expected <ParameterRef name=\"...\"/>",
                     c->config_file, ref->line);
            xml_free(root);
            return -1;
        }

        def = catalog_find(&plant->catalog, name);
        if (def == NULL) {
            snprintf(error, error_size, "%s: line %d: parameter \"%s\" is not in the catalog",
                     c->config_file, ref->line, name);
            xml_free(root);
            return -1;
        }

        if (controller_find_param(c, name) != NULL) {
            snprintf(error, error_size, "%s: line %d: parameter \"%s\" is added twice",
                     c->config_file, ref->line, name);
            xml_free(root);
            return -1;
        }

        if (controller_add_param(c, def) != 0) {
            snprintf(error, error_size, "%s: too many parameters (max %d)",
                     c->config_file, MAX_PARAMS);
            xml_free(root);
            return -1;
        }
    }

    xml_free(root);
    return 0;
}

static int load_controller(Plant *plant, XmlNode *node, Controller *parent,
                           char *error, int error_size)
{
    const char *id, *config;
    Controller *c;
    int i;

    if (strcmp(node->name, "Controller") != 0) {
        snprintf(error, error_size, "plant.xml: line %d: expected <Controller>, found <%s>",
                 node->line, node->name);
        return -1;
    }

    id = xml_get_attr(node, "id");
    config = xml_get_attr(node, "config");

    if (!is_valid_name(id)) {
        snprintf(error, error_size, "plant.xml: line %d: invalid controller id \"%s\"",
                 node->line, id ? id : "");
        return -1;
    }

    if (find_anywhere(plant->root, id) != NULL) {
        snprintf(error, error_size, "plant.xml: line %d: controller \"%s\" appears twice",
                 node->line, id);
        return -1;
    }

    c = controller_new(id, config);
    if (c == NULL) {
        snprintf(error, error_size, "out of memory");
        return -1;
    }
    if (controller_add_child(parent, c) != 0) {
        controller_free(c);
        snprintf(error, error_size, "plant.xml: line %d: too many controllers under \"%s\"",
                 node->line, parent->id);
        return -1;
    }

    if (config != NULL) {
        if (load_controller_file(plant, c, error, error_size) != 0)
            return -1;
    }

    for (i = 0; i < node->child_count; i++) {
        if (load_controller(plant, node->children[i], c, error, error_size) != 0)
            return -1;
    }
    return 0;
}

static int load_plant(Plant *plant, char *error, int error_size)
{
    const char *file = "plant.xml";
    char path[MAX_PATH + 64];
    char xml_error[256];
    XmlNode *root;
    const char *name;
    int i;

    make_path(plant, file, path, sizeof(path));
    root = xml_parse_file(path, xml_error, sizeof(xml_error));
    if (root == NULL) {
        snprintf(error, error_size, "%s: %s", file, xml_error);
        return -1;
    }

    if (strcmp(root->name, "Plant") != 0) {
        snprintf(error, error_size, "%s: root element must be <Plant>", file);
        xml_free(root);
        return -1;
    }

    name = xml_get_attr(root, "name");
    if (name != NULL)
        strncpy(plant->name, name, MAX_NAME - 1);

    for (i = 0; i < root->child_count; i++) {
        if (load_controller(plant, root->children[i], plant->root, error, error_size) != 0) {
            xml_free(root);
            return -1;
        }
    }

    xml_free(root);
    return 0;
}

int config_load(Plant *plant, char *error, int error_size)
{
    if (load_catalog(plant, error, error_size) != 0)
        return -1;
    if (load_plant(plant, error, error_size) != 0)
        return -1;
    return 0;
}

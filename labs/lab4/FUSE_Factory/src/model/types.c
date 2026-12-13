#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "model/types.h"

const char *role_to_string(Role role)
{
    if (role == ROLE_OTHER) return "other";
    if (role == ROLE_USER) return "user";
    if (role == ROLE_ADMIN) return "admin";
    return "nobody";
}

int string_to_role(const char *text, Role *role)
{
    if (strcmp(text, "other") == 0) { *role = ROLE_OTHER; return 0; }
    if (strcmp(text, "user") == 0)  { *role = ROLE_USER;  return 0; }
    if (strcmp(text, "admin") == 0) { *role = ROLE_ADMIN; return 0; }
    return -1;
}

const char *type_to_string(ParamType type)
{
    if (type == TYPE_FLOAT32)
        return "FLOAT32";
    return "SINT64";
}

int string_to_type(const char *text, ParamType *type)
{
    if (strcmp(text, "FLOAT32") == 0) { *type = TYPE_FLOAT32; return 0; }
    if (strcmp(text, "SINT64") == 0)  { *type = TYPE_SINT64;  return 0; }
    return -1;
}

int type_size(ParamType type)
{
    if (type == TYPE_FLOAT32)
        return 4;
    return 8;
}

const char *state_to_string(State state)
{
    if (state == STATE_INVALID) return "invalid";
    if (state == STATE_VALID) return "valid";
    if (state == STATE_READY) return "ready";
    return "running";
}

int parse_value(ParamType type, const char *text, Value *value)
{
    char *end;

    if (text[0] == '\0' || text[0] == '\n')
        return -1;

    if (type == TYPE_FLOAT32)
        value->f = strtof(text, &end);
    else
        value->i = strtoll(text, &end, 10);

    if (end == text)
        return -1;

    if (*end == '\n')
        end++;
    if (*end != '\0')
        return -1;

    return 0;
}

void format_value(ParamType type, Value value, char *buf, int size)
{
    if (type == TYPE_FLOAT32)
        snprintf(buf, size, "%.2f\n", value.f);
    else
        snprintf(buf, size, "%lld\n", value.i);
}

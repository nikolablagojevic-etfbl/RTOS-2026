#ifndef TYPES_H
#define TYPES_H

#define MAX_NAME 64
#define MAX_PATH 256

typedef enum {
    ROLE_OTHER = 0,
    ROLE_USER = 1,
    ROLE_ADMIN = 2,
    ROLE_NOBODY = 3
} Role;

typedef enum {
    TYPE_FLOAT32,
    TYPE_SINT64
} ParamType;

typedef enum {
    STATE_INVALID,
    STATE_VALID,
    STATE_READY,
    STATE_RUNNING
} State;

typedef struct {
    float f;
    long long i;
} Value;

const char *role_to_string(Role role);
int string_to_role(const char *text, Role *role);

const char *type_to_string(ParamType type);
int string_to_type(const char *text, ParamType *type);
int type_size(ParamType type);

const char *state_to_string(State state);

int parse_value(ParamType type, const char *text, Value *value);

void format_value(ParamType type, Value value, char *buf, int size);

#endif

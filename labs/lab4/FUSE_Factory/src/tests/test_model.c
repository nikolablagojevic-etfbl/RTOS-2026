#include <stdio.h>
#include <string.h>

#include "model/plant.h"

int failed = 0;

void check(int ok, const char *text)
{
    if (ok) {
        printf("  ok    %s\n", text);
    } else {
        printf("  FAIL  %s\n", text);
        failed++;
    }
}

int main(void)
{
    Plant plant;
    Value v;
    char buf[64];
    ParamDef temp, limit;
    ParamDef *t, *l;
    Controller *line, *motor;
    Param *p;

    printf("[types]\n");
    check(parse_value(TYPE_FLOAT32, "25.5\n", &v) == 0 && v.f == 25.5f, "\"25.5\" is a valid FLOAT32");
    check(parse_value(TYPE_FLOAT32, "abc", &v) == -1, "\"abc\" is rejected");
    check(parse_value(TYPE_SINT64, "-42", &v) == 0 && v.i == -42, "\"-42\" is a valid SINT64");
    check(parse_value(TYPE_SINT64, "1.5", &v) == -1, "\"1.5\" is rejected for SINT64");
    check(type_size(TYPE_FLOAT32) == 4 && type_size(TYPE_SINT64) == 8, "sizes are 4 and 8");
    v.f = 25.0f;
    format_value(TYPE_FLOAT32, v, buf, sizeof(buf));
    check(strcmp(buf, "25.00\n") == 0, "25.0 is printed as \"25.00\"");

    printf("[catalog]\n");
    check(plant_init(&plant, "config", ROLE_USER) == 0, "plant created");

    memset(&temp, 0, sizeof(temp));
    strcpy(temp.name, "temperature");
    temp.id = 1003;
    temp.type = TYPE_FLOAT32;
    temp.default_value.f = 25.0f;
    temp.writeable = 0;
    temp.read_role = ROLE_USER;
    temp.write_role = ROLE_NOBODY;

    memset(&limit, 0, sizeof(limit));
    strcpy(limit.name, "velocityLimit");
    limit.id = 1004;
    limit.type = TYPE_FLOAT32;
    limit.default_value.f = 100.0f;
    limit.writeable = 1;
    limit.read_role = ROLE_USER;
    limit.write_role = ROLE_USER;

    check(catalog_add(&plant.catalog, &temp) == 0, "temperature added to catalog");
    check(catalog_add(&plant.catalog, &limit) == 0, "velocityLimit added to catalog");
    check(catalog_add(&plant.catalog, &temp) == -1, "duplicate temperature rejected");
    check(plant.catalog.count == 2, "catalog has 2 parameters");

    t = catalog_find(&plant.catalog, "temperature");
    l = catalog_find(&plant.catalog, "velocityLimit");
    check(t != NULL && t->id == 1003, "temperature found, id 1003");
    check(catalog_find(&plant.catalog, "banana") == NULL, "unknown name not found");

    printf("[access]\n");
    check(!can_read(t, ROLE_OTHER), "other cannot read temperature");
    check(can_read(t, ROLE_USER), "user can read temperature");
    check(!can_write(t, ROLE_ADMIN), "admin cannot write temperature (writeable=false)");
    check(can_write(l, ROLE_USER), "user can write velocityLimit");
    check(!can_write(l, ROLE_OTHER), "other cannot write velocityLimit");

    printf("[controllers]\n");
    line = controller_new("line-1", "controllers/line-1.xml");
    motor = controller_new("motor-a", "controllers/motor-a.xml");
    controller_add_child(plant.root, line);
    controller_add_child(line, motor);
    check(controller_find_child(plant.root, "line-1") == line, "line-1 is under root");
    check(controller_find_child(line, "motor-a") == motor, "motor-a is under line-1");
    check(motor->parent == line, "motor-a parent is line-1");
    check(motor->state == STATE_INVALID, "new controller is invalid");

    printf("[parameters]\n");
    check(controller_add_param(motor, t) == 0, "temperature added to motor-a");
    p = controller_find_param(motor, "temperature");
    check(p != NULL && p->value.f == 25.0f, "temperature starts at 25.0");
    check(controller_add_param(motor, t) == -1, "adding temperature again fails");
    check(controller_add_param(motor, l) == 0, "velocityLimit added to motor-a");
    check(motor->param_count == 2, "motor-a has 2 parameters");
    check(controller_remove_param(motor, "temperature") == 0, "temperature removed");
    check(controller_remove_param(motor, "temperature") == -1, "removing it again fails");
    check(motor->param_count == 1, "motor-a has 1 parameter");

    plant_free(&plant);

    if (failed == 0)
        printf("\nALL TESTS PASSED\n");
    else
        printf("\n%d TEST(S) FAILED\n", failed);
    return failed;
}

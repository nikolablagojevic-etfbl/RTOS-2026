#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "config/config.h"
#include "xml/xml_parser.h"

#define TEST_DIR "/tmp/fuse_factory_test"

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

void write_file(const char *name, const char *text)
{
    char path[256];
    FILE *f;

    snprintf(path, sizeof(path), "%s/%s", TEST_DIR, name);
    f = fopen(path, "w");
    if (f == NULL) {
        printf("cannot write %s\n", path);
        return;
    }
    fputs(text, f);
    fclose(f);
}

int xml_ok(const char *text, char *error, int size)
{
    XmlNode *root;
    write_file("test.xml", text);
    root = xml_parse_file(TEST_DIR "/test.xml", error, size);
    if (root == NULL)
        return 0;
    xml_free(root);
    return 1;
}

void test_xml(void)
{
    char error[256];
    XmlNode *root;

    printf("[xml parser]\n");

    write_file("test.xml",
        "<?xml version=\"1.0\"?>\n"
        "<!-- comment -->\n"
        "<A x=\"1\" y='two'>\n"
        "    <B/>\n"
        "    <C z=\"3\"></C>\n"
        "</A>\n");
    root = xml_parse_file(TEST_DIR "/test.xml", error, sizeof(error));
    check(root != NULL, "valid file is parsed");
    if (root != NULL) {
        check(strcmp(root->name, "A") == 0, "root is <A>");
        check(strcmp(xml_get_attr(root, "x"), "1") == 0, "attribute x=\"1\"");
        check(strcmp(xml_get_attr(root, "y"), "two") == 0, "attribute y='two'");
        check(xml_get_attr(root, "nope") == NULL, "missing attribute gives NULL");
        check(root->child_count == 2, "<A> has 2 children");
        check(strcmp(root->children[0]->name, "B") == 0, "self-closing <B/>");
        check(strcmp(root->children[1]->name, "C") == 0, "<C></C> with open + close tag");
        xml_free(root);
    }

    check(!xml_ok("<A><B></A>", error, sizeof(error)), "mismatched tags rejected");
    printf("          -> %s\n", error);
    check(!xml_ok("<A>\n<B/>\n", error, sizeof(error)), "unclosed tag rejected");
    printf("          -> %s\n", error);
    check(!xml_ok("<A x=1/>", error, sizeof(error)), "attribute without quotes rejected");
    printf("          -> %s\n", error);
    check(!xml_ok("<A x=\"1\" x=\"2\"/>", error, sizeof(error)), "duplicate attribute rejected");
    printf("          -> %s\n", error);
    check(!xml_ok("<A/><B/>", error, sizeof(error)), "two root elements rejected");
    printf("          -> %s\n", error);
}

void test_real_config(void)
{
    Plant plant;
    char error[512];
    Controller *line, *motor;
    ParamDef *def;
    Param *param;

    printf("[config/ folder]\n");
    if (plant_init(&plant, "config", ROLE_ADMIN) != 0) {
        check(0, "plant created (config folder not found)");
        return;
    }
    check(1, "plant created");
    check(config_load(&plant, error, sizeof(error)) == 0, "config loaded without errors");

    check(strcmp(plant.name, "factory") == 0, "plant name is factory");
    check(plant.catalog.count == 10, "catalog has 10 parameters");

    def = catalog_find(&plant.catalog, "position");
    if (def == NULL)
        check(0, "position is in the catalog");
    else
        check(def->type == TYPE_SINT64, "position is SINT64");

    def = catalog_find(&plant.catalog, "velocityLimit");
    if (def == NULL) {
        check(0, "velocityLimit is in the catalog");
    } else {
        check(def->writeable == 1, "velocityLimit is writeable");
        check(def->write_role == ROLE_USER, "velocityLimit write role is user");
    }

    def = catalog_find(&plant.catalog, "temperature");
    if (def == NULL)
        check(0, "temperature is in the catalog");
    else
        check(def->write_role == ROLE_NOBODY, "temperature has no write role");

    line = controller_find_child(plant.root, "line-1");
    check(line != NULL, "line-1 exists");
    if (line != NULL) {
        check(line->state == STATE_INVALID, "line-1 is invalid (no parameters)");
        motor = controller_find_child(line, "motor-a");
        check(motor != NULL, "motor-a is inside line-1");
        if (motor != NULL) {
            check(motor->param_count == 3, "motor-a has 3 parameters");
            check(motor->state == STATE_READY, "motor-a is ready");
            param = controller_find_param(motor, "temperature");
            if (param == NULL)
                check(0, "motor-a has a temperature parameter");
            else
                check(param->value.f == 25.0f, "temperature = 25.0 (defaultValue)");
        }
    }

    printf("\n");
    plant_print(&plant);
    printf("\n");
    plant_free(&plant);
}

const char *GOOD_CATALOG =
    "<ParameterCatalog>\n"
    "  <Parameter name=\"temperature\" id=\"1003\" type=\"FLOAT32\" defaultValue=\"25.0\" writeable=\"false\">\n"
    "    <Access><Read role=\"user\"/></Access>\n"
    "  </Parameter>\n"
    "</ParameterCatalog>\n";

const char *GOOD_PLANT =
    "<Plant name=\"p\">\n"
    "  <Controller id=\"m\" config=\"controllers/m.xml\"/>\n"
    "</Plant>\n";

const char *GOOD_MOTOR =
    "<Controller id=\"m\">\n"
    "  <ParameterRef name=\"temperature\"/>\n"
    "</Controller>\n";

void expect_error(const char *what, const char *catalog, const char *plant_xml,
                  const char *motor)
{
    Plant plant;
    char error[512];
    int result;

    write_file("parameter-catalog.xml", catalog);
    write_file("plant.xml", plant_xml);
    remove(TEST_DIR "/controllers/m.xml");
    if (motor != NULL)
        write_file("controllers/m.xml", motor);

    if (plant_init(&plant, TEST_DIR, ROLE_ADMIN) != 0) {
        check(0, "plant created (test folder not found)");
        return;
    }
    result = config_load(&plant, error, sizeof(error));
    plant_free(&plant);

    check(result == -1, what);
    if (result == -1)
        printf("          -> %s\n", error);
}

void test_bad_configs(void)
{
    Plant plant;
    char error[512];

    printf("[bad configurations]\n");

    write_file("parameter-catalog.xml", GOOD_CATALOG);
    write_file("plant.xml", GOOD_PLANT);
    write_file("controllers/m.xml", GOOD_MOTOR);
    if (plant_init(&plant, TEST_DIR, ROLE_ADMIN) != 0) {
        check(0, "plant created (test folder not found)");
    } else {
        check(config_load(&plant, error, sizeof(error)) == 0, "small good config loads");
        plant_free(&plant);
    }

    expect_error("broken XML",
        "<ParameterCatalog><Parameter></ParameterCatalog>", GOOD_PLANT, GOOD_MOTOR);

    expect_error("unknown type",
        "<ParameterCatalog>\n"
        "  <Parameter name=\"x\" id=\"1\" type=\"INT8\" defaultValue=\"0\" writeable=\"false\"/>\n"
        "</ParameterCatalog>\n", GOOD_PLANT, NULL);

    expect_error("unknown role",
        "<ParameterCatalog>\n"
        "  <Parameter name=\"x\" id=\"1\" type=\"FLOAT32\" defaultValue=\"0\" writeable=\"false\">\n"
        "    <Access><Read role=\"boss\"/></Access>\n"
        "  </Parameter>\n"
        "</ParameterCatalog>\n", GOOD_PLANT, NULL);

    expect_error("invalid defaultValue",
        "<ParameterCatalog>\n"
        "  <Parameter name=\"x\" id=\"1\" type=\"SINT64\" defaultValue=\"1.5\" writeable=\"false\"/>\n"
        "</ParameterCatalog>\n", GOOD_PLANT, NULL);

    expect_error("duplicate parameter in catalog",
        "<ParameterCatalog>\n"
        "  <Parameter name=\"x\" id=\"1\" type=\"FLOAT32\" defaultValue=\"0\" writeable=\"false\"/>\n"
        "  <Parameter name=\"x\" id=\"2\" type=\"FLOAT32\" defaultValue=\"0\" writeable=\"false\"/>\n"
        "</ParameterCatalog>\n", GOOD_PLANT, NULL);

    expect_error("controller XML file does not exist", GOOD_CATALOG, GOOD_PLANT, NULL);

    expect_error("parameter not in catalog", GOOD_CATALOG, GOOD_PLANT,
        "<Controller id=\"m\"><ParameterRef name=\"banana\"/></Controller>\n");

    expect_error("parameter added twice to a controller", GOOD_CATALOG, GOOD_PLANT,
        "<Controller id=\"m\">\n"
        "  <ParameterRef name=\"temperature\"/>\n"
        "  <ParameterRef name=\"temperature\"/>\n"
        "</Controller>\n");

    expect_error("invalid controller name",
        GOOD_CATALOG, "<Plant><Controller id=\"a/b\"/></Plant>\n", NULL);

    expect_error("same controller twice (cycle)", GOOD_CATALOG,
        "<Plant>\n"
        "  <Controller id=\"a\">\n"
        "    <Controller id=\"a\"/>\n"
        "  </Controller>\n"
        "</Plant>\n", NULL);
}

int main(void)
{
    mkdir(TEST_DIR, 0755);
    mkdir(TEST_DIR "/controllers", 0755);

    test_xml();
    test_real_config();
    test_bad_configs();

    if (failed == 0)
        printf("\nALL TESTS PASSED\n");
    else
        printf("\n%d TEST(S) FAILED\n", failed);
    return failed;
}

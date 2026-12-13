#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "xml/xml_parser.h"

typedef struct {
    char *text;
    int pos;
    int line;
    char *error;
    int error_size;
} Parser;

static char peek(Parser *p)
{
    return p->text[p->pos];
}

static void advance(Parser *p)
{
    if (p->text[p->pos] == '\n')
        p->line++;
    p->pos++;
}

static int starts_with(Parser *p, const char *s)
{
    return strncmp(p->text + p->pos, s, strlen(s)) == 0;
}

static void skip_spaces(Parser *p)
{
    while (peek(p) != '\0' && isspace((unsigned char)peek(p)))
        advance(p);
}

static void set_error(Parser *p, const char *message)
{
    snprintf(p->error, p->error_size, "line %d: %s", p->line, message);
}

static int skip_until(Parser *p, const char *end)
{
    int i;
    while (peek(p) != '\0' && !starts_with(p, end))
        advance(p);
    if (peek(p) == '\0')
        return -1;
    for (i = 0; i < (int)strlen(end); i++)
        advance(p);
    return 0;
}

static int skip_misc(Parser *p)
{
    while (1) {
        skip_spaces(p);
        if (starts_with(p, "<?")) {
            if (skip_until(p, "?>") != 0) {
                set_error(p, "<? is never closed with ?>");
                return -1;
            }
        } else if (starts_with(p, "<!--")) {
            if (skip_until(p, "-->") != 0) {
                set_error(p, "comment is never closed with -->");
                return -1;
            }
        } else {
            return 0;
        }
    }
}

static int is_name_char(char c)
{
    return isalnum((unsigned char)c) || c == '_' || c == '-' || c == '.' || c == ':';
}

static int read_name(Parser *p, char *out, int size)
{
    int n = 0;

    if (!is_name_char(peek(p))) {
        set_error(p, "expected a name");
        return -1;
    }
    while (is_name_char(peek(p))) {
        if (n >= size - 1) {
            set_error(p, "name is too long");
            return -1;
        }
        out[n] = peek(p);
        n++;
        advance(p);
    }
    out[n] = '\0';
    return 0;
}

static int read_attribute(Parser *p, XmlNode *node)
{
    XmlAttr *attr;
    char quote;
    int n = 0;
    char message[128];

    if (node->attr_count >= XML_MAX_ATTRS) {
        set_error(p, "too many attributes");
        return -1;
    }
    attr = &node->attrs[node->attr_count];

    if (read_name(p, attr->name, XML_MAX_NAME) != 0)
        return -1;

    skip_spaces(p);
    if (peek(p) != '=') {
        set_error(p, "expected '=' after attribute name");
        return -1;
    }
    advance(p);
    skip_spaces(p);

    quote = peek(p);
    if (quote != '"' && quote != '\'') {
        set_error(p, "attribute value must be in quotes");
        return -1;
    }
    advance(p);

    while (peek(p) != quote) {
        if (peek(p) == '\0' || peek(p) == '<') {
            set_error(p, "attribute value is not closed");
            return -1;
        }
        if (n >= XML_MAX_VALUE - 1) {
            set_error(p, "attribute value is too long");
            return -1;
        }
        attr->value[n] = peek(p);
        n++;
        advance(p);
    }
    attr->value[n] = '\0';
    advance(p);

    if (xml_get_attr(node, attr->name) != NULL) {
        snprintf(message, sizeof(message), "attribute '%s' appears twice", attr->name);
        set_error(p, message);
        return -1;
    }
    node->attr_count++;
    return 0;
}

static XmlNode *parse_element(Parser *p)
{
    XmlNode *node;
    XmlNode *child;
    char closing[XML_MAX_NAME];
    char message[256];

    if (peek(p) != '<') {
        set_error(p, "expected '<'");
        return NULL;
    }
    advance(p);

    node = calloc(1, sizeof(XmlNode));
    if (node == NULL) {
        set_error(p, "out of memory");
        return NULL;
    }
    node->line = p->line;

    if (read_name(p, node->name, XML_MAX_NAME) != 0)
        goto fail;

    while (1) {
        skip_spaces(p);
        if (starts_with(p, "/>")) {

            advance(p);
            advance(p);
            return node;
        }
        if (peek(p) == '>') {

            advance(p);
            break;
        }
        if (peek(p) == '\0') {
            set_error(p, "unexpected end of file inside a tag");
            goto fail;
        }
        if (read_attribute(p, node) != 0)
            goto fail;
    }

    while (1) {

        while (peek(p) != '\0' && peek(p) != '<')
            advance(p);

        if (peek(p) == '\0') {
            snprintf(message, sizeof(message), "<%s> from line %d is never closed",
                     node->name, node->line);
            set_error(p, message);
            goto fail;
        }

        if (starts_with(p, "<!--")) {
            if (skip_until(p, "-->") != 0) {
                set_error(p, "comment is never closed with -->");
                goto fail;
            }
            continue;
        }

        if (starts_with(p, "</")) {

            advance(p);
            advance(p);
            if (read_name(p, closing, XML_MAX_NAME) != 0)
                goto fail;
            if (strcmp(closing, node->name) != 0) {
                snprintf(message, sizeof(message),
                         "closing tag </%s> does not match <%s> from line %d",
                         closing, node->name, node->line);
                set_error(p, message);
                goto fail;
            }
            skip_spaces(p);
            if (peek(p) != '>') {
                set_error(p, "expected '>' at the end of the closing tag");
                goto fail;
            }
            advance(p);
            return node;
        }

        if (node->child_count >= XML_MAX_CHILDREN) {
            set_error(p, "too many child elements");
            goto fail;
        }
        child = parse_element(p);
        if (child == NULL)
            goto fail;
        node->children[node->child_count] = child;
        node->child_count++;
    }

fail:
    xml_free(node);
    return NULL;
}

static char *read_file(const char *path)
{
    FILE *f;
    long size;
    char *text;

    f = fopen(path, "r");
    if (f == NULL)
        return NULL;

    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);

    text = malloc(size + 1);
    if (text == NULL) {
        fclose(f);
        return NULL;
    }
    size = fread(text, 1, size, f);
    text[size] = '\0';
    fclose(f);
    return text;
}

XmlNode *xml_parse_file(const char *path, char *error, int error_size)
{
    Parser p;
    XmlNode *root;

    p.text = read_file(path);
    if (p.text == NULL) {
        snprintf(error, error_size, "cannot open file");
        return NULL;
    }
    p.pos = 0;
    p.line = 1;
    p.error = error;
    p.error_size = error_size;

    root = NULL;
    if (skip_misc(&p) == 0) {
        if (peek(&p) == '\0')
            set_error(&p, "file has no root element");
        else
            root = parse_element(&p);
    }

    if (root != NULL) {
        if (skip_misc(&p) != 0 || peek(&p) != '\0') {
            if (peek(&p) != '\0')
                set_error(&p, "extra content after the root element");
            xml_free(root);
            root = NULL;
        }
    }

    free(p.text);
    return root;
}

const char *xml_get_attr(XmlNode *node, const char *name)
{
    int i;
    for (i = 0; i < node->attr_count; i++) {
        if (strcmp(node->attrs[i].name, name) == 0)
            return node->attrs[i].value;
    }
    return NULL;
}

void xml_free(XmlNode *node)
{
    int i;
    if (node == NULL)
        return;
    for (i = 0; i < node->child_count; i++)
        xml_free(node->children[i]);
    free(node);
}

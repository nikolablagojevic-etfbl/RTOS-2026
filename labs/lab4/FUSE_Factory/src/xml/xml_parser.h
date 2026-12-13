#ifndef XML_PARSER_H
#define XML_PARSER_H

#define XML_MAX_NAME 64
#define XML_MAX_VALUE 256
#define XML_MAX_ATTRS 16
#define XML_MAX_CHILDREN 64

typedef struct {
    char name[XML_MAX_NAME];
    char value[XML_MAX_VALUE];
} XmlAttr;

typedef struct XmlNode {
    char name[XML_MAX_NAME];
    XmlAttr attrs[XML_MAX_ATTRS];
    int attr_count;
    struct XmlNode *children[XML_MAX_CHILDREN];
    int child_count;
    int line;
} XmlNode;

XmlNode *xml_parse_file(const char *path, char *error, int error_size);

const char *xml_get_attr(XmlNode *node, const char *name);

void xml_free(XmlNode *node);

#endif

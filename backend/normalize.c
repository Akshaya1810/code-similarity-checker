#include "ast.h"
#include <string.h>   
void normalize(ASTNode* node) {
    if (!node) return;

    if (strcmp(node->type, "VAR") == 0)
        strcpy(node->value, "VAR");

    if (strcmp(node->type, "CONST") == 0)
        strcpy(node->value, "CONST");

    normalize(node->left);
    normalize(node->right);
}
#include <string.h>
#include "ast.h"

int treeEdit(ASTNode* a, ASTNode* b) {
    if (!a && !b) return 0;
    if (!a || !b) return 1;

    int cost = strcmp(a->type, b->type) == 0 ? 0 : 1;

    return cost +
           treeEdit(a->left, b->left) +
           treeEdit(a->right, b->right);
}
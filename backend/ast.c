#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ast.h"

ASTNode* createNode(char* type, char* value) {
    ASTNode* node = (ASTNode*)malloc(sizeof(ASTNode));
    strcpy(node->type, type);
    strcpy(node->value, value);
    node->left = node->right = node->next = NULL;
    return node;
}

void printAST(ASTNode* root, int level) {
    if (!root) return;

    for (int i = 0; i < level; i++) printf("  ");
    printf("%s (%s)\n", root->type, root->value);

    printAST(root->left, level + 1);
    printAST(root->right, level + 1);
    printAST(root->next, level);
}
void exportAST(ASTNode* root, FILE* fp) {
    if (!root) {
        fprintf(fp, "null");
        return;
    }

    fprintf(fp, "{ \"name\":\"%s:%s\"", root->type, root->value);

    /* left/right represent the main binary structure */
    if (root->left || root->right) {
        fprintf(fp, ", \"children\":[");
        if (root->left) exportAST(root->left, fp);
        if (root->left && root->right) fprintf(fp, ",");
        if (root->right) exportAST(root->right, fp);
        fprintf(fp, "]");
    }

    /* next is used as a sibling/sequence link (e.g., stmt_list) */
    if (root->next) {
        fprintf(fp, ", \"next\":");
        exportAST(root->next, fp);
    }

    fprintf(fp, "}");
}

void freeAST(ASTNode* root) {
    if (!root) return;
    freeAST(root->left);
    freeAST(root->right);
    freeAST(root->next);
    free(root);
}
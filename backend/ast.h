#ifndef AST_H
#define AST_H
#include <stdio.h> 
typedef struct ASTNode {
    char type[50];
    char value[50];
    struct ASTNode *left;
    struct ASTNode *right;
    struct ASTNode *next;
} ASTNode;

ASTNode* createNode(char* type, char* value);
void printAST(ASTNode* root, int level);
void exportAST(ASTNode* root, FILE* fp);
void freeAST(ASTNode* root);

#endif
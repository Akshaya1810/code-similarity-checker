%code requires {
    #include "ast.h"
}

%{
#include <stdio.h>
#include <stdlib.h>
#include "ast.h"

ASTNode* root;

void yyerror(const char* s) { printf("Error: %s\n", s); }
int yylex(void);
%}

%union {
    char* str;
    ASTNode* node;
}

%token <str> ID NUMBER
%token IF ELSE WHILE TYPE RETURN
%token LBRACE RBRACE LPAREN RPAREN SEMICOLON ASSIGN
%token PLUS MINUS MUL DIV
%token LT GT LE GE EQ NE

%left PLUS MINUS
%left MUL DIV
%left LT LE GT GE EQ NE

%nonassoc LOWER_THAN_ELSE
%nonassoc ELSE

%type <node> program func_list func
%type <node> stmt_list stmt block
%type <node> expr

%%

program:
    func_list           { root = $1; }
;

func_list:
      func
    | func_list func    { $1->next = $2; $$ = $1; }
;

func:
      TYPE ID LPAREN RPAREN block
        {
            $$ = createNode("FUNC", $2);
            $$->right = $5;        /* body is stmt_list */
        }
;

block:
      LBRACE stmt_list RBRACE   { $$ = $2; }
    | LBRACE RBRACE             { $$ = NULL; }
;

stmt_list:
      stmt
    | stmt_list stmt   { $1->next = $2; $$ = $1; }
;

stmt:
      TYPE ID SEMICOLON
        {
            $$ = createNode("DECL", $2);
        }
    | ID ASSIGN expr SEMICOLON
        {
            $$ = createNode("ASSIGN", "=");
            $$->left  = createNode("VAR", $1);
            $$->right = $3;
        }
    | IF LPAREN expr RPAREN stmt %prec LOWER_THAN_ELSE
        {
            $$ = createNode("IF", "");
            $$->left  = $3;   /* condition */
            $$->right = $5;   /* then */
        }
    | IF LPAREN expr RPAREN stmt ELSE stmt
        {
            $$ = createNode("IFELSE", "");
            $$->left = $3;    /* condition */

            ASTNode* branch = createNode("BRANCH", "");
            branch->left  = $5;   /* then */
            branch->right = $7;   /* else */
            $$->right = branch;
        }
    | WHILE LPAREN expr RPAREN stmt
        {
            $$ = createNode("WHILE", "");
            $$->left  = $3;   /* condition */
            $$->right = $5;   /* body or block */
        }
    | RETURN expr SEMICOLON
        {
            $$ = createNode("RETURN", "");
            $$->left = $2;
        }
    | block
        {
            $$ = $1;
        }
;

expr:
      expr PLUS expr
        {
            $$ = createNode("BINOP", "+");
            $$->left  = $1;
            $$->right = $3;
        }
    | expr MINUS expr
        {
            $$ = createNode("BINOP", "-");
            $$->left  = $1;
            $$->right = $3;
        }
    | expr MUL expr
        {
            $$ = createNode("BINOP", "*");
            $$->left  = $1;
            $$->right = $3;
        }
    | expr DIV expr
        {
            $$ = createNode("BINOP", "/");
            $$->left  = $1;
            $$->right = $3;
        }
    | expr LT expr
        {
            $$ = createNode("CMP", "<");
            $$->left  = $1;
            $$->right = $3;
        }
    | expr LE expr
        {
            $$ = createNode("CMP", "<=");
            $$->left  = $1;
            $$->right = $3;
        }
    | expr GT expr
        {
            $$ = createNode("CMP", ">");
            $$->left  = $1;
            $$->right = $3;
        }
    | expr GE expr
        {
            $$ = createNode("CMP", ">=");
            $$->left  = $1;
            $$->right = $3;
        }
    | expr EQ expr
        {
            $$ = createNode("CMP", "==");
            $$->left  = $1;
            $$->right = $3;
        }
    | expr NE expr
        {
            $$ = createNode("CMP", "!=");
            $$->left  = $1;
            $$->right = $3;
        }
    | LPAREN expr RPAREN
        {
            $$ = $2;
        }
    | ID LPAREN RPAREN
        {
            $$ = createNode("CALL", $1);
        }
    | ID
        {
            $$ = createNode("VAR", $1);
        }
    | NUMBER
        {
            $$ = createNode("CONST", $1);
        }
;

%%


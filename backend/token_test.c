#include <stdio.h>
#include "parser.tab.h"

extern FILE* yyin;
extern char* yytext;
extern YYSTYPE yylval;
extern int yylex(void);

const char* tokName(int t) {
  switch (t) {
    case ID: return "ID";
    case NUMBER: return "NUMBER";
    case IF: return "IF";
    case ELSE: return "ELSE";
    case WHILE: return "WHILE";
    case TYPE: return "TYPE";
    case RETURN: return "RETURN";
    case LBRACE: return "LBRACE";
    case RBRACE: return "RBRACE";
    case LPAREN: return "LPAREN";
    case RPAREN: return "RPAREN";
    case SEMICOLON: return "SEMICOLON";
    case ASSIGN: return "ASSIGN";
    case PLUS: return "PLUS";
    case MINUS: return "MINUS";
    case MUL: return "MUL";
    case DIV: return "DIV";
    case LT: return "LT";
    case GT: return "GT";
    case LE: return "LE";
    case GE: return "GE";
    case EQ: return "EQ";
    case NE: return "NE";
    default: return "OTHER";
  }
}

int main(int argc, char** argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s <file>\n", argv[0]);
    return 2;
  }
  yyin = fopen(argv[1], "r");
  if (!yyin) {
    perror("fopen");
    return 1;
  }

  for (;;) {
    int t = yylex();
    if (t == 0) break; // EOF
    printf("%d %-10s yytext='%s'", t, tokName(t), yytext ? yytext : "");
    if (t == ID || t == NUMBER) {
      printf(" yylval.str='%s'", yylval.str ? yylval.str : "");
    }
    printf("\n");
  }

  fclose(yyin);
  return 0;
}


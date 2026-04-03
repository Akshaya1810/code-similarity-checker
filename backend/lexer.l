%{
#include "parser.tab.h"
#include "ast.h"
%}

%option noyywrap

%%
"if"        { return IF; }
"else"      { return ELSE; }
"while"     { return WHILE; }
"int"       { return TYPE; }
"return"    { return RETURN; }

"<="        { return LE; }
">="        { return GE; }
"=="        { return EQ; }
"!="        { return NE; }
"<"         { return LT; }
">"         { return GT; }

"+"         { return PLUS; }
"-"         { return MINUS; }
"*"         { return MUL; }
"/"         { return DIV; }

[0-9]+      { yylval.str = strdup(yytext); return NUMBER; }
[a-zA-Z_][a-zA-Z0-9_]*  { yylval.str = strdup(yytext); return ID; }

"{"         { return LBRACE; }
"}"         { return RBRACE; }
"("         { return LPAREN; }
")"         { return RPAREN; }
";"         { return SEMICOLON; }
"="         { return ASSIGN; }

[ \t\r\n]+  ;
.           ;
%%


#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "ast.h"

extern ASTNode* root;
extern int yyparse();
extern FILE* yyin;

void normalize(ASTNode*);
float similarity(ASTNode*, ASTNode*);
void generateReport(float);
float computeLineSimilarity(const char*, const char*);
float computeLineSimilarityScore(const char*, const char*);

static int is_ident_char(char c) {
    return isalnum((unsigned char)c) || c == '_';
}

static char* rewrite_int_comma_decls(const char* src) {
    // Rewrites patterns like: `int a, b, c;` -> `int a; int b; int c;`
    // This matches the grammar's limited DECL support: TYPE ID SEMICOLON.
    size_t len = strlen(src);
    char* out = (char*)malloc(len * 3 + 1);
    if (!out) return NULL;

    size_t o = 0;
    size_t i = 0;
    while (i < len) {
        if (src[i] == 'i' && i + 2 < len && src[i + 1] == 'n' && src[i + 2] == 't') {
            int leftOk = (i == 0) ? 1 : !is_ident_char(src[i - 1]);
            int rightOk = (i + 3 < len) ? !is_ident_char(src[i + 3]) : 1;
            if (leftOk && rightOk && i + 3 < len && isspace((unsigned char)src[i + 3])) {
                size_t k = i + 3;

                // Skip whitespace after `int` keyword.
                while (k < len && isspace((unsigned char)src[k])) k++;

                if (k < len && (isalpha((unsigned char)src[k]) || src[k] == '_')) {
                    char ids[32][64];
                    size_t idCount = 0;

                    while (k < len) {
                        if (idCount >= 31) break;

                        size_t s0 = k;
                        while (k < len && is_ident_char(src[k])) k++;
                        size_t idLen = k - s0;
                        if (idLen == 0 || idLen >= 64) break;

                        memcpy(ids[idCount], src + s0, idLen);
                        ids[idCount][idLen] = '\0';
                        idCount++;

                        while (k < len && isspace((unsigned char)src[k])) k++;

                        if (k < len && src[k] == ',') {
                            k++; // consume comma
                            while (k < len && isspace((unsigned char)src[k])) k++;
                            if (!(k < len && (isalpha((unsigned char)src[k]) || src[k] == '_'))) break;
                            continue;
                        }
                        break;
                    }

                    while (k < len && isspace((unsigned char)src[k])) k++;
                    if (k < len && src[k] == ';' && idCount >= 2) {
                        // Rewrite: emit `int <id>;` for each identifier.
                        for (size_t idx = 0; idx < idCount; idx++) {
                            o += snprintf(out + o, (len * 3 + 1) - o, "int %s;", ids[idx]);
                            if (idx + 1 < idCount) out[o++] = ' ';
                        }
                        k++; // consume ';'
                        i = k;
                        continue;
                    }
                }
            }
        }

        out[o++] = src[i++];
    }

    out[o] = '\0';
    return out;
}

static int parseToAST(const char* path, ASTNode** outAst) {
    *outAst = NULL;

    // The bundled parser grammar supports:
    //   - function definitions with empty parameter list: TYPE ID() { ... }
    //   - function calls with empty argument list: ID()
    // Your dashboard examples use calls/definitions with arguments (e.g., total(10)).
    // To keep AST visualization working, we preprocess by stripping contents inside
    // parentheses for any identifier followed by `(...)`, converting it to `()`.
    // Note: This is AST-only preprocessing; heatmap/report are still based on original code.
    FILE* f0 = fopen(path, "r");
    if (!f0) return -1;
    fseek(f0, 0, SEEK_END);
    long len = ftell(f0);
    fseek(f0, 0, SEEK_SET);
    if (len < 0) {
        fclose(f0);
        return -1;
    }
    char* src = (char*)malloc((size_t)len + 1);
    if (!src) {
        fclose(f0);
        return -1;
    }
    size_t rd = fread(src, 1, (size_t)len, f0);
    src[rd] = '\0';
    fclose(f0);

    // Preprocess into out buffer; we only remove content, so src length is safe.
    char* out = (char*)malloc((size_t)len + 1);
    if (!out) {
        free(src);
        return -1;
    }

    const char* keywords[] = {"if", "while", "return"};

    size_t o = 0;
    size_t i = 0;
    while (i < (size_t)len) {
        char c = src[i];

        // Start of identifier?
        if ((isalpha((unsigned char)c) || c == '_')) {
            size_t start = i;
            size_t j = i + 1;
            while (j < (size_t)len) {
                char cj = src[j];
                if (isalnum((unsigned char)cj) || cj == '_') j++;
                else break;
            }

            size_t idLen = j - start;
            char ident[64];
            if (idLen >= sizeof(ident)) idLen = sizeof(ident) - 1;
            memcpy(ident, src + start, idLen);
            ident[idLen] = '\0';

            // Look ahead for '(' after optional whitespace.
            size_t k = j;
            while (k < (size_t)len && isspace((unsigned char)src[k])) k++;

            if (k < (size_t)len && src[k] == '(') {
                int isKeyword = 0;
                for (size_t kw = 0; kw < sizeof(keywords) / sizeof(keywords[0]); kw++) {
                    if (strcmp(ident, keywords[kw]) == 0) {
                        isKeyword = 1;
                        break;
                    }
                }

                if (!isKeyword) {
                    // Find matching ')' with nesting support.
                    int depth = 1;
                    size_t p = k + 1;
                    while (p < (size_t)len && depth > 0) {
                        if (src[p] == '(') depth++;
                        else if (src[p] == ')') depth--;
                        p++;
                    }
                    if (depth == 0) {
                        // Write ident + "()"
                        memcpy(out + o, ident, strlen(ident));
                        o += strlen(ident);
                        out[o++] = '(';
                        out[o++] = ')';
                        // Skip to after ')'
                        i = p;
                        continue;
                    }
                }
            }

            // Not a call/definition we rewrite; copy identifier as-is.
            memcpy(out + o, src + start, j - start);
            o += (j - start);
            i = j;
            continue;
        }

        out[o++] = src[i++];
    }
    out[o] = '\0';

    // Second pass: rewrite comma-separated declarations like `int a, b;`
    // into separate `int a; int b;` statements so the limited grammar parses them.
    {
        char* rewritten = rewrite_int_comma_decls(out);
        if (rewritten) {
            free(out);
            out = rewritten;
        }
    }

    // Write temp file for the parser.
    static int tmpId = 0;
    tmpId++;
    char tempPath[256];
    snprintf(tempPath, sizeof(tempPath), "../output/ast_input_tmp_%d.c", tmpId);
    FILE* f1 = fopen(tempPath, "w");
    if (!f1) {
        free(src);
        free(out);
        return -1;
    }
    fwrite(out, 1, strlen(out), f1);
    fclose(f1);

    // (Debug) Preprocessed input artifact disabled by default.
    // If you need it again, re-enable the debug block.
#if 0
    {
        char debugPath[256];
        snprintf(debugPath, sizeof(debugPath), "../output/ast_preprocessed_%d.c", tmpId);
        FILE* dbg = fopen(debugPath, "w");
        if (dbg) {
            fwrite(out, 1, strlen(out), dbg);
            fclose(dbg);
        }
    }
#endif

    FILE* f = fopen(tempPath, "r");
    if (!f) {
        remove(tempPath);
        free(src);
        free(out);
        return -1;
    }

    yyin = f;
    root = NULL;
    int rc = yyparse();
    fclose(f);

    // Debug: keep preprocessed temp file so we can inspect what reaches yyparse().
    // remove(tempPath);
    free(src);
    free(out);

    if (rc != 0) {
        *outAst = NULL;
        return rc;
    }

#if 0
    // Temporary debug: verify what the parser actually built (including `next` links).
    printAST(root, 0);
#endif

    *outAst = root;
    return 0;
}

static void writeASTJson(const char* outPath, ASTNode* ast) {
    FILE* fp = fopen(outPath, "w");
    if (!fp) return;
    exportAST(ast, fp);
    fclose(fp);
}

static int ends_with(const char* s, const char* suffix) {
    size_t sl = strlen(s);
    size_t su = strlen(suffix);
    if (sl < su) return 0;
    return strcmp(s + (sl - su), suffix) == 0;
}

static int cmp_cstr(const void* a, const void* b) {
    const char* sa = *(const char* const*)a;
    const char* sb = *(const char* const*)b;
    return strcmp(sa, sb);
}

int main(int argc, char** argv) {
    const char* uploadsDir = "../uploads";

    const char* code1 = NULL;
    const char* code2 = NULL;

    int batch = 0;
    const char* batchDir = NULL;

    if (argc <= 1) {
        static char d1[256];
        static char d2[256];
        snprintf(d1, sizeof(d1), "%s/code1.c", uploadsDir);
        snprintf(d2, sizeof(d2), "%s/code2.c", uploadsDir);
        code1 = d1;
        code2 = d2;
    } else if (argc >= 4 && strcmp(argv[1], "--pair") == 0) {
        code1 = argv[2];
        code2 = argv[3];
    } else if (argc >= 3 && strcmp(argv[1], "--batch") == 0) {
        batch = 1;
        batchDir = argv[2];
    } else {
        fprintf(stderr,
                "Usage:\n"
                "  %s            (default: ../uploads/code1.c vs code2.c)\n"
                "  %s --pair file1 file2\n"
                "  %s --batch dir_with_c_files\n",
                argv[0], argv[0], argv[0]);
        return 2;
    }

    if (batch) {
        DIR* dir = opendir(batchDir);
        if (!dir) {
            fprintf(stderr, "Error: could not open batch dir: %s\n", batchDir);
            return 1;
        }

        char** files = NULL;
        size_t cap = 0;
        size_t n = 0;

        struct dirent* ent;
        while ((ent = readdir(dir)) != NULL) {
            if (ent->d_name[0] == '.') continue;
            if (!ends_with(ent->d_name, ".c")) continue;
            if (n + 1 > cap) {
                cap = cap ? cap * 2 : 32;
                files = (char**)realloc(files, sizeof(char*) * cap);
            }
            size_t len = strlen(ent->d_name);
            char* full = (char*)malloc(strlen(batchDir) + 1 + len + 1);
            snprintf(full, strlen(batchDir) + 1 + len + 1, "%s/%s", batchDir, ent->d_name);
            files[n++] = full;
        }
        closedir(dir);

        if (n == 0) {
            fprintf(stderr, "Error: no .c files found in %s\n", batchDir);
            free(files);
            return 1;
        }

        qsort(files, n, sizeof(char*), cmp_cstr);

        /* Compute line-based similarity matrix (fast, robust for large programs). */
        float* matrix = (float*)malloc(sizeof(float) * n * n);
        for (size_t i = 0; i < n; i++) {
            for (size_t j = 0; j < n; j++) {
                float s = (i == j) ? 1.0f : computeLineSimilarityScore(files[i], files[j]);
                matrix[i * n + j] = s;
            }
        }

        /* Write matrix + file list for dashboard */
        FILE* fp = fopen("../output/matrix.json", "w");
        if (fp) {
            fprintf(fp, "[\n");
            for (size_t i = 0; i < n; i++) {
                fprintf(fp, "  [");
                for (size_t j = 0; j < n; j++) {
                    if (j) fprintf(fp, ", ");
                    fprintf(fp, "%.3f", matrix[i * n + j]);
                }
                fprintf(fp, "]%s\n", (i + 1 < n) ? "," : "");
            }
            fprintf(fp, "]\n");
            fclose(fp);
        }

        FILE* fl = fopen("../output/batch_files.json", "w");
        if (fl) {
            fprintf(fl, "[");
            for (size_t i = 0; i < n; i++) {
                if (i) fprintf(fl, ",");
                /* Keep only base filename for readability */
                const char* base = strrchr(files[i], '/');
                base = base ? base + 1 : files[i];
                fprintf(fl, "\"%s\"", base);
            }
            fprintf(fl, "]\n");
            fclose(fl);
        }

        printf("Batch done: %zu files\n", n);

        for (size_t i = 0; i < n; i++) free(files[i]);
        free(files);
        free(matrix);
        return 0;
    }

    ASTNode* ast1 = NULL;
    ASTNode* ast2 = NULL;
    if (parseToAST(code1, &ast1) != 0) {
        ast1 = NULL;
    }
    if (parseToAST(code2, &ast2) != 0) {
        ast2 = NULL;
    }

    /* Normalization requested: treat VAR/CONST values uniformly. */
    normalize(ast1);
    normalize(ast2);

    float astScore = (ast1 && ast2) ? similarity(ast1, ast2) : 0.0f;
    float lineScore = computeLineSimilarity(code1, code2);

    /* Weighted similarity: structure+value + heatmap/line signal. */
    float score = 0.0f;
    if (astScore > 0.0f) score = 0.6f * astScore + 0.4f * lineScore;
    else score = lineScore;
    if (score < 0.0f) score = 0.0f;
    if (score > 1.0f) score = 1.0f;

    printf("Similarity: %.2f\n", score);
    generateReport(score);

    /* AST visualization (best-effort; if parse fails, export null). */
    writeASTJson("../output/ast1.json", ast1);
    writeASTJson("../output/ast2.json", ast2);

    freeAST(ast1);
    freeAST(ast2);
    return 0;
}
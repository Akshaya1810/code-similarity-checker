#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void ensure_output_dir(void) {
    struct stat st;
    if (stat("../output", &st) == 0) return;
    mkdir("../output", 0777);
}

static uint64_t fnv1a64_update(uint64_t h, const char* s) {
    while (s && *s) {
        h ^= (unsigned char)*s++;
        h *= 1099511628211ULL;
    }
    return h;
}

static uint64_t fnv1a64_str(const char* s) {
    uint64_t h = 14695981039346656037ULL;
    return fnv1a64_update(h, s);
}

static int is_keyword(const char* tok) {
    /* Keep a few keywords distinct; everything else becomes ID. */
    return strcmp(tok, "if") == 0 || strcmp(tok, "else") == 0 || strcmp(tok, "while") == 0 ||
           strcmp(tok, "for") == 0 || strcmp(tok, "return") == 0 || strcmp(tok, "int") == 0;
}

static uint64_t hash_normalized_line(const char* line) {
    /* Normalize: identifiers -> ID, numbers -> NUM, keywords preserved. */
    uint64_t h = 14695981039346656037ULL;
    const char* p = line;
    while (*p) {
        if (isalpha((unsigned char)*p) || *p == '_') {
            char tok[128];
            int k = 0;
            while ((isalnum((unsigned char)*p) || *p == '_') && k < (int)sizeof(tok) - 1) {
                tok[k++] = *p++;
            }
            tok[k] = '\0';
            if (is_keyword(tok)) {
                h = fnv1a64_update(h, tok);
            } else {
                h = fnv1a64_update(h, "ID");
            }
        } else if (isdigit((unsigned char)*p)) {
            while (isdigit((unsigned char)*p)) p++;
            h = fnv1a64_update(h, "NUM");
        } else {
            /* skip punctuation/whitespace; we only care about token sequence */
            p++;
        }
        h = fnv1a64_update(h, "|");
    }
    return h;
}

static char** read_lines(const char* path, int* out_n, int max_lines) {
    *out_n = 0;
    FILE* f = fopen(path, "r");
    if (!f) return NULL;

    char** lines = NULL;
    size_t cap = 0;
    char* buf = NULL;
    size_t buflen = 0;

    while (1) {
        ssize_t nread = getline(&buf, &buflen, f);
        if (nread < 0) break;
        if (*out_n >= max_lines) break;

        /* Strip trailing newline for stable hashing/JSON display */
        while (nread > 0 && (buf[nread - 1] == '\n' || buf[nread - 1] == '\r')) {
            buf[nread - 1] = '\0';
            nread--;
        }

        if (*out_n + 1 > (int)cap) {
            cap = cap ? cap * 2 : 256;
            lines = (char**)realloc(lines, sizeof(char*) * cap);
        }
        lines[*out_n] = (char*)malloc((size_t)nread + 1);
        memcpy(lines[*out_n], buf, (size_t)nread + 1);
        (*out_n)++;
    }

    free(buf);
    fclose(f);
    return lines;
}

typedef struct {
    int i;
    int j;
} Pair;

typedef struct {
    uint64_t h;
    int idx;
} HashIdx;

static int cmp_hashidx(const void* A, const void* B) {
    const HashIdx* a = (const HashIdx*)A;
    const HashIdx* b = (const HashIdx*)B;
    if (a->h < b->h) return -1;
    if (a->h > b->h) return 1;
    return 0;
}

/* Compute normalized-line similarity used for heatmaps.
 * If writeJson!=0, it writes ../output/line_heatmap.json and ../output/lcs.json as well. */
static float computeLineSimilarityInternal(const char* f1, const char* f2, int writeJson) {
    if (writeJson) ensure_output_dir();

    const int MAX_LINES = 800; /* cap to keep DP/memory bounded */
    int n = 0, m = 0;
    char** lines1 = read_lines(f1, &n, MAX_LINES);
    char** lines2 = read_lines(f2, &m, MAX_LINES);
    if (!lines1 || !lines2 || n == 0 || m == 0) {
        if (lines1) {
            for (int i = 0; i < n; i++) free(lines1[i]);
            free(lines1);
        }
        if (lines2) {
            for (int j = 0; j < m; j++) free(lines2[j]);
            free(lines2);
        }
        /* Fallback if we can't read files. */
        if (writeJson) {
            FILE* out = fopen("../output/line_heatmap.json", "w");
            if (out) {
                fprintf(out, "{ \"lines1\":[], \"lines2\":[], \"scores1\":[], \"scores2\":[], \"bestJ1\":[], \"bestI2\":[] }");
                fclose(out);
            }
        }
        return 0.0f;
    }

    uint64_t* sig1 = (uint64_t*)malloc(sizeof(uint64_t) * (size_t)n);
    uint64_t* sig2 = (uint64_t*)malloc(sizeof(uint64_t) * (size_t)m);
    for (int i = 0; i < n; i++) sig1[i] = hash_normalized_line(lines1[i]);
    for (int j = 0; j < m; j++) sig2[j] = hash_normalized_line(lines2[j]);

    /* Membership-based best matches (works even when we skip DP). */
    int* bestJ1 = (int*)malloc(sizeof(int) * (size_t)n);
    int* bestI2 = (int*)malloc(sizeof(int) * (size_t)m);
    float* scores1 = (float*)malloc(sizeof(float) * (size_t)n);
    float* scores2 = (float*)malloc(sizeof(float) * (size_t)m);

    /* Build a tiny signature -> first index lookup via sorting. */
    uint64_t* sig2Copy = (uint64_t*)malloc(sizeof(uint64_t) * (size_t)m);
    int* idx2Copy = (int*)malloc(sizeof(int) * (size_t)m);
    for (int j = 0; j < m; j++) {
        sig2Copy[j] = sig2[j];
        idx2Copy[j] = j;
    }

    /* Simple selection sort isn't ideal; use qsort with parallel index. */
    /* Pack as pairs for sorting. */
    HashIdx* arr = (HashIdx*)malloc(sizeof(HashIdx) * (size_t)m);
    for (int j = 0; j < m; j++) { arr[j].h = sig2Copy[j]; arr[j].idx = idx2Copy[j]; }
    free(sig2Copy);
    free(idx2Copy);
    qsort(arr, (size_t)m, sizeof(HashIdx), cmp_hashidx);

    /* Compress to unique hashes with first index */
    uint64_t* uniqSig = (uint64_t*)malloc(sizeof(uint64_t) * (size_t)m);
    int* uniqFirst = (int*)malloc(sizeof(int) * (size_t)m);
    int u = 0;
    for (int j = 0; j < m; j++) {
        if (j == 0 || arr[j].h != arr[j - 1].h) {
            uniqSig[u] = arr[j].h;
            uniqFirst[u] = arr[j].idx;
            u++;
        }
    }
    free(arr);

    /* Helper lookup via binary search */
    for (int i = 0; i < n; i++) {
        int lo = 0, hi = u - 1;
        int found = -1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            if (uniqSig[mid] == sig1[i]) {
                found = uniqFirst[mid];
                break;
            } else if (uniqSig[mid] < sig1[i]) {
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        }
        bestJ1[i] = found;
        scores1[i] = (found >= 0) ? 0.7f : 0.0f;
    }

    /* Symmetric for B -> A */
    uint64_t* sig1Copy = (uint64_t*)malloc(sizeof(uint64_t) * (size_t)n);
    int* idx1Copy = (int*)malloc(sizeof(int) * (size_t)n);
    for (int i = 0; i < n; i++) { sig1Copy[i] = sig1[i]; idx1Copy[i] = i; }
    HashIdx* arrB = (HashIdx*)malloc(sizeof(HashIdx) * (size_t)n);
    for (int i = 0; i < n; i++) { arrB[i].h = sig1Copy[i]; arrB[i].idx = idx1Copy[i]; }
    free(sig1Copy);
    free(idx1Copy);

    qsort(arrB, (size_t)n, sizeof(HashIdx), cmp_hashidx);
    uint64_t* uniqSigA = (uint64_t*)malloc(sizeof(uint64_t) * (size_t)n);
    int* uniqFirstA = (int*)malloc(sizeof(int) * (size_t)n);
    int ua = 0;
    for (int i = 0; i < n; i++) {
        if (i == 0 || arrB[i].h != arrB[i - 1].h) {
            uniqSigA[ua] = arrB[i].h;
            uniqFirstA[ua] = arrB[i].idx;
            ua++;
        }
    }
    free(arrB);

    for (int j = 0; j < m; j++) {
        int lo = 0, hi = ua - 1;
        int found = -1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            if (uniqSigA[mid] == sig2[j]) {
                found = uniqFirstA[mid];
                break;
            } else if (uniqSigA[mid] < sig2[j]) {
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        }
        bestI2[j] = found;
        scores2[j] = (found >= 0) ? 0.7f : 0.0f;
    }

    free(uniqSig);
    free(uniqFirst);
    free(uniqSigA);
    free(uniqFirstA);

    /* Optional full LCS pairs when sizes are moderate. */
    int lcsLen = 0;
    Pair* pairs = NULL;
    int pairCount = 0;
    char* inLcsA = (char*)calloc((size_t)n, 1);
    char* inLcsB = (char*)calloc((size_t)m, 1);

    int maxForLcs = 500;
    long long cells = (long long)n * (long long)m;
    if (n <= maxForLcs && m <= maxForLcs && cells <= 2000000LL) {
        int width = m + 1;
        int* dp = (int*)calloc((size_t)(n + 1) * (size_t)(m + 1), sizeof(int));

        for (int i = 1; i <= n; i++) {
            for (int j = 1; j <= m; j++) {
                if (sig1[i - 1] == sig2[j - 1]) {
                    dp[i * width + j] = dp[(i - 1) * width + (j - 1)] + 1;
                } else {
                    int a = dp[(i - 1) * width + j];
                    int b = dp[i * width + (j - 1)];
                    dp[i * width + j] = (a > b) ? a : b;
                }
            }
        }

        lcsLen = dp[n * width + m];
        pairs = (Pair*)malloc(sizeof(Pair) * (size_t)lcsLen);
        int k = 0;

        int i = n, j = m;
        while (i > 0 && j > 0) {
            if (sig1[i - 1] == sig2[j - 1]) {
                if (k < lcsLen) {
                    pairs[k].i = i - 1;
                    pairs[k].j = j - 1;
                }
                k++;
                inLcsA[i - 1] = 1;
                inLcsB[j - 1] = 1;
                i--;
                j--;
            } else {
                int up = dp[(i - 1) * width + j];
                int left = dp[i * width + (j - 1)];
                if (up >= left)
                    i--;
                else
                    j--;
            }
        }

        /* Backtrack fills pairs from end to start; reverse them. */
        pairCount = (k < lcsLen) ? k : lcsLen;
        for (int a = 0; a < pairCount / 2; a++) {
            Pair tmp = pairs[a];
            pairs[a] = pairs[pairCount - 1 - a];
            pairs[pairCount - 1 - a] = tmp;
        }

        free(dp);
    }

    /* If a line is part of LCS, boost it for the heatmap. */
    for (int i = 0; i < n; i++) {
        if (inLcsA[i]) scores1[i] = 1.0f;
    }
    for (int j = 0; j < m; j++) {
        if (inLcsB[j]) scores2[j] = 1.0f;
    }

    float lineScore = 0.0f;
    if (n > 0 && m > 0) {
        /* Normalize LCS length to [0,1] */
        int denom = (n > m) ? n : m;
        lineScore = (denom > 0) ? ((float)lcsLen / (float)denom) : 0.0f;
        if (lineScore < 0.0f) lineScore = 0.0f;
        if (lineScore > 1.0f) lineScore = 1.0f;
    }

    /* Write heatmap JSON for the dashboard */
    FILE* hp = NULL;
    if (writeJson) hp = fopen("../output/line_heatmap.json", "w");
    if (hp) {
        fprintf(hp, "{\n");
        fprintf(hp, "  \"lines1\":[");
        for (int i = 0; i < n; i++) {
            if (i) fprintf(hp, ",");
            /* Escape minimal: quotes and backslashes */
            fprintf(hp, "\"");
            for (const char* p = lines1[i]; *p; p++) {
                if (*p == '\"' || *p == '\\') fprintf(hp, "\\%c", *p);
                else if (*p == '\n' || *p == '\r') fprintf(hp, " ");
                else fprintf(hp, "%c", *p);
            }
            fprintf(hp, "\"");
        }
        fprintf(hp, "],\n");

        fprintf(hp, "  \"lines2\":[");
        for (int j = 0; j < m; j++) {
            if (j) fprintf(hp, ",");
            fprintf(hp, "\"");
            for (const char* p = lines2[j]; *p; p++) {
                if (*p == '\"' || *p == '\\') fprintf(hp, "\\%c", *p);
                else if (*p == '\n' || *p == '\r') fprintf(hp, " ");
                else fprintf(hp, "%c", *p);
            }
            fprintf(hp, "\"");
        }
        fprintf(hp, "],\n");

        fprintf(hp, "  \"scores1\":[");
        for (int i = 0; i < n; i++) {
            if (i) fprintf(hp, ",");
            fprintf(hp, "%.3f", scores1[i]);
        }
        fprintf(hp, "],\n");

        fprintf(hp, "  \"scores2\":[");
        for (int j = 0; j < m; j++) {
            if (j) fprintf(hp, ",");
            fprintf(hp, "%.3f", scores2[j]);
        }
        fprintf(hp, "],\n");

        fprintf(hp, "  \"bestJ1\":[");
        for (int i = 0; i < n; i++) {
            if (i) fprintf(hp, ",");
            fprintf(hp, "%d", bestJ1[i]);
        }
        fprintf(hp, "],\n");

        fprintf(hp, "  \"bestI2\":[");
        for (int j = 0; j < m; j++) {
            if (j) fprintf(hp, ",");
            fprintf(hp, "%d", bestI2[j]);
        }
        fprintf(hp, "],\n");

        fprintf(hp, "  \"lcsPairs\":[");
        for (int k = 0; k < pairCount; k++) {
            if (k) fprintf(hp, ",");
            fprintf(hp, "[%d,%d]", pairs[k].i, pairs[k].j);
        }
        fprintf(hp, "],\n");

        fprintf(hp, "  \"lcsLength\":%d\n", lcsLen);
        fprintf(hp, "}\n");
        fclose(hp);
    }

    /* Back-compat LCS JSON (previous dashboard/consumer might use it). */
    if (writeJson) {
        FILE* out = fopen("../output/lcs.json", "w");
        if (out) {
            fprintf(out, "{ \"lcsLength\": %d }", lcsLen);
            fclose(out);
        }
    }

    /* Cleanup */
    for (int i = 0; i < n; i++) free(lines1[i]);
    for (int j = 0; j < m; j++) free(lines2[j]);
    free(lines1);
    free(lines2);
    free(sig1);
    free(sig2);
    free(bestJ1);
    free(bestI2);
    free(scores1);
    free(scores2);
    free(pairs);
    free(inLcsA);
    free(inLcsB);

    return lineScore;
}

float computeLineSimilarity(const char* f1, const char* f2) {
    return computeLineSimilarityInternal(f1, f2, 1);
}

float computeLineSimilarityScore(const char* f1, const char* f2) {
    return computeLineSimilarityInternal(f1, f2, 0);
}
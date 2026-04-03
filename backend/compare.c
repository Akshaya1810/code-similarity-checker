#include "ast.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static float nodeWeight(const ASTNode* n) {
    if (!n) return 0.0f;
    /* Higher weight for control-structure-like nodes. */
    if (strcmp(n->type, "IF") == 0) return 2.0f;
    if (strcmp(n->type, "WHILE") == 0) return 2.0f;
    if (strcmp(n->type, "FOR") == 0) return 2.0f;
    if (strcmp(n->type, "FUNC") == 0) return 3.0f;
    if (strcmp(n->type, "DECL") == 0) return 1.5f;
    if (strcmp(n->type, "ASSIGN") == 0) return 1.5f;
    if (strcmp(n->type, "RETURN") == 0) return 1.5f;
    if (strcmp(n->type, "VAR") == 0) return 0.6f;
    if (strcmp(n->type, "CONST") == 0) return 0.6f;
    return 1.0f;
}

static float totalWeight(ASTNode* node) {
    if (!node) return 0.0f;
    return nodeWeight(node) + totalWeight(node->left) + totalWeight(node->right) + totalWeight(node->next);
}

static float matchWeight(ASTNode* a, ASTNode* b) {
    if (!a || !b) return 0.0f;

    float score = 0.0f;
    if (strcmp(a->type, b->type) == 0) {
        score += nodeWeight(a);
        /* When normalized identifiers/constants match, we can boost a bit more. */
        if (strcmp(a->value, b->value) == 0) score += nodeWeight(a) * 0.5f;
    }

    score += matchWeight(a->left, b->left);
    score += matchWeight(a->right, b->right);
    score += matchWeight(a->next, b->next);
    return score;
}

static uint64_t fnv1a64_update(uint64_t h, const char* s) {
    /* FNV-1a 64-bit */
    while (s && *s) {
        h ^= (unsigned char)*s++;
        h *= 1099511628211ULL;
    }
    return h;
}

static uint64_t combine(uint64_t a, uint64_t b) {
    /* A cheap mixing function */
    uint64_t x = a ^ (b + 0x9e3779b97f4a7c15ULL + (a << 6) + (a >> 2));
    x ^= (x >> 30);
    x *= 0xbf58476d1ce4e5b9ULL;
    x ^= (x >> 27);
    x *= 0x94d049bb133111ebULL;
    x ^= (x >> 31);
    return x;
}

static int nodeCount(ASTNode* node) {
    if (!node) return 0;
    return 1 + nodeCount(node->left) + nodeCount(node->right) + nodeCount(node->next);
}

static uint64_t collectSubtreeHashes(ASTNode* node, uint64_t* hashes, int* count, int maxCount) {
    if (!node) return 0x123456789abcdef0ULL;

    uint64_t lh = collectSubtreeHashes(node->left, hashes, count, maxCount);
    uint64_t rh = collectSubtreeHashes(node->right, hashes, count, maxCount);
    uint64_t nh = collectSubtreeHashes(node->next, hashes, count, maxCount);

    uint64_t h = 14695981039346656037ULL;
    h = fnv1a64_update(h, node->type);
    h = fnv1a64_update(h, node->value);
    h = combine(h, lh);
    h = combine(h, rh);
    h = combine(h, nh);

    if (*count < maxCount) {
        hashes[*count] = h;
        (*count)++;
    }
    return h;
}

static int cmp_u64(const void* a, const void* b) {
    uint64_t ua = *(const uint64_t*)a;
    uint64_t ub = *(const uint64_t*)b;
    if (ua < ub) return -1;
    if (ua > ub) return 1;
    return 0;
}

static int dedup_u64(uint64_t* arr, int n) {
    if (n <= 0) return 0;
    qsort(arr, n, sizeof(uint64_t), cmp_u64);
    int w = 1;
    for (int i = 1; i < n; i++) {
        if (arr[i] != arr[w - 1]) {
            arr[w++] = arr[i];
        }
    }
    return w;
}

static float subtreeJaccard(ASTNode* a, ASTNode* b) {
    const int MAX_SUBTREES = 50000; /* cap for very large programs */

    int cntA = nodeCount(a);
    int cntB = nodeCount(b);
    if (cntA == 0 && cntB == 0) return 0.0f;
    if (cntA == 0 || cntB == 0) return 0.0f;

    int capA = cntA < MAX_SUBTREES ? cntA : MAX_SUBTREES;
    int capB = cntB < MAX_SUBTREES ? cntB : MAX_SUBTREES;

    uint64_t* hashesA = (uint64_t*)malloc(sizeof(uint64_t) * (capA > 0 ? capA : 1));
    uint64_t* hashesB = (uint64_t*)malloc(sizeof(uint64_t) * (capB > 0 ? capB : 1));
    if (!hashesA || !hashesB) {
        free(hashesA);
        free(hashesB);
        return 0.0f;
    }

    int nA = 0, nB = 0;
    collectSubtreeHashes(a, hashesA, &nA, capA);
    collectSubtreeHashes(b, hashesB, &nB, capB);

    nA = dedup_u64(hashesA, nA);
    nB = dedup_u64(hashesB, nB);

    int i = 0, j = 0;
    int inter = 0;
    while (i < nA && j < nB) {
        if (hashesA[i] == hashesB[j]) {
            inter++;
            i++;
            j++;
        } else if (hashesA[i] < hashesB[j]) {
            i++;
        } else {
            j++;
        }
    }
    int uni = nA + nB - inter;

    free(hashesA);
    free(hashesB);

    if (uni <= 0) return 0.0f;
    return (float)inter / (float)uni;
}

static float similarityNodes(ASTNode* a, ASTNode* b) {
    float wA = totalWeight(a);
    float wB = totalWeight(b);
    float wMax = (wA > wB) ? wA : wB;
    if (wMax <= 0.0f) return 0.0f;

    float structureSim = matchWeight(a, b) / wMax;
    if (structureSim < 0.0f) structureSim = 0.0f;
    if (structureSim > 1.0f) structureSim = 1.0f;

    float subSim = subtreeJaccard(a, b);
    if (subSim < 0.0f) subSim = 0.0f;
    if (subSim > 1.0f) subSim = 1.0f;

    /* Combine structure alignment and partial-subtree overlap. */
    return 0.65f * structureSim + 0.35f * subSim;
}

float similarity(ASTNode* a, ASTNode* b) {
    if (!a || !b) return 0.0f;
    return similarityNodes(a, b);
}
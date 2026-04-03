#include <math.h>

float cosine(int* A, int* B, int n) {
    float dot=0, normA=0, normB=0;

    for(int i=0;i<n;i++){
        dot += A[i]*B[i];
        normA += A[i]*A[i];
        normB += B[i]*B[i];
    }

    return dot / (sqrt(normA)*sqrt(normB));
}
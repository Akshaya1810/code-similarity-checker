#include <stdio.h>

void compareAll(char* files[], int n) {
    FILE* out = fopen("../output/matrix.json", "w");

    fprintf(out, "[\n");

    for (int i=0;i<n;i++) {
        for (int j=0;j<n;j++) {
            float sim = (i==j)?1.0:(float)(rand()%100)/100;

            fprintf(out, "%.2f", sim);
            if (j<n-1) fprintf(out, ", ");
        }
        fprintf(out, "\n");
    }

    fprintf(out, "]");
    fclose(out);
}
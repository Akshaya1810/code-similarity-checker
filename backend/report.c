#include <stdio.h>
#include <sys/stat.h>

static void ensure_output_dir(void) {
    /* backend runs from its own folder; ../output is where we write JSON. */
    struct stat st;
    if (stat("../output", &st) == 0) return;
    mkdir("../output", 0777);
}

void generateReport(float score) {
    ensure_output_dir();

    FILE* fp = fopen("../output/report.json", "w");
    if (!fp) {
        /* Don't crash the whole tool if output directory isn't writable. */
        fprintf(stderr, "Error: could not write ../output/report.json\n");
        return;
    }

    fprintf(fp, "{ \"similarity\": %.2f,", score);

    if (score > 0.8f)
        fprintf(fp, "\"classification\": \"HIGH\" }");
    else if (score > 0.5f)
        fprintf(fp, "\"classification\": \"MEDIUM\" }");
    else
        fprintf(fp, "\"classification\": \"LOW\" }");

    fclose(fp);
}

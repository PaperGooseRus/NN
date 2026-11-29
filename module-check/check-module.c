#include "diagnostics.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const scenarios[] = {
    "Normal", "PhysicalSwap", "SoftwareSwap", "DoubleSwap", "LossOfResponse"
};
static void pair(const double values[CHANNELS])
{
    printf("[%.15g,%.15g]", values[0], values[1]);
}

static void number(double value)
{
    if (isnan(value)) fputs("null", stdout);
    else printf("%.15g", value);
}

static void print_line(const char *line, void *ctx)
{
    (void)ctx;
    puts(line);
}

static void json_report(const Sample trace[STEPS], Residuals r)
{
    fputs("{\"trace\":[", stdout);
    for (int i = 0; i < STEPS; ++i) {
        const Sample *s = &trace[i];
        printf("%s{\"step\":%d,\"u\":", i ? "," : "", i + 1);
        pair(s->u);
        fputs(",\"v\":", stdout);
        if (s->has_probe) pair(s->v);
        else fputs("null", stdout);
        fputs(",\"z\":", stdout);
        pair(s->z);
        fputs(",\"x\":", stdout);
        pair(s->x);
        fputs(",\"next\":", stdout);
        pair(s->next);
        putchar('}');
    }
    const char *names[] = {"physical", "software", "response"};
    double values[] = {r.physical, r.software, r.response};
    fputs("],\"diagnosis\":{\"residuals\":{", stdout);
    for (int i = 0; i < 3; ++i) {
        printf("\"%s\":", names[i]);
        number(values[i]);
        putchar(',');
    }
    printf("\"endToEnd\":%.15g},\"scores\":{", r.end_to_end);
    for (int i = 0; i < 3; ++i) {
        printf("%s\"%s\":", i ? "," : "", names[i]);
        number(score(values[i]));
    }
    puts("}}}");
}

int main(int argc, char **argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    Scenario mode = PHYSICAL_SWAP;
    bool probe = true, json = false, selected = false;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--json") == 0) json = true;
        else if (strcmp(argv[i], "--without-receiver-probe") == 0) probe = false;
        else {
            size_t j = 0, count = sizeof scenarios / sizeof scenarios[0];
            while (j < count && strcmp(argv[i], scenarios[j]) != 0) ++j;
            if (selected || j == count) {
                fprintf(stderr, "Запуск: %s [Normal|PhysicalSwap|SoftwareSwap|DoubleSwap|LossOfResponse] "
                                "[--without-receiver-probe] [--json]\n", argv[0]);
                return EXIT_FAILURE;
            }
            mode = (Scenario)j;
            selected = true;
        }
    }
    Sample trace[STEPS] = {0};
    simulate(mode, probe, trace);
    Residuals r = measure(trace);
    if (json) json_report(trace, r);
    else explain(trace, r, print_line, NULL);
    return EXIT_SUCCESS;
}

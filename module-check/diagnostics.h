#ifndef DIAGNOSTICS_H
#define DIAGNOSTICS_H
#include <stdbool.h>

enum { CHANNELS = 2, STEPS = 2 };
typedef enum { NORMAL, PHYSICAL_SWAP, SOFTWARE_SWAP, DOUBLE_SWAP, LOSS_OF_RESPONSE } Scenario;
typedef struct { double cell[CHANNELS][CHANNELS]; } Matrix;
typedef struct { Matrix h, s, a, k; } Model;
Model model_for(Scenario mode);
enum { FEATURES = 3, HIDDEN = 6 };
extern const double w1[HIDDEN][FEATURES], b1[HIDDEN], w2[FEATURES][HIDDEN];
void evaluate_network(const double inputs[FEATURES], double hidden[HIDDEN], double outputs[FEATURES]);
typedef struct {
    double u[CHANNELS], v[CHANNELS], z[CHANNELS];
    double x[CHANNELS], next[CHANNELS];
    bool has_probe;
} Sample;

typedef struct {
    double physical, software, response, end_to_end;
} Residuals;

void simulate(Scenario mode, bool probe, Sample trace[STEPS]);
Residuals measure(const Sample trace[STEPS]);
double score(double residual);
typedef void (*ReportLine)(const char *, void *);
void explain(const Sample trace[STEPS], Residuals r, ReportLine emit, void *ctx);
#endif

#include "diagnostics.h"
#include <math.h>
#include <stdio.h>

static const Model nominal = {
    .h = {{{1,0},{0,1}}}, .s = {{{1,0},{0,1}}},
    .a = {{{0.5,0},{0,0.25}}}, .k = {{{0.4,0},{0,0.3}}}
};

Model model_for(Scenario mode)
{
    Model model = nominal;
    const Matrix swap = {{{0,1},{1,0}}};
    if (mode == PHYSICAL_SWAP || mode == DOUBLE_SWAP) model.h = swap;
    if (mode == SOFTWARE_SWAP || mode == DOUBLE_SWAP) model.s = swap;
    if (mode == LOSS_OF_RESPONSE) model.k.cell[0][0] = 0;
    return model;
}

static double component(const Matrix *matrix, int row, const double pair[CHANNELS])
{
    return matrix->cell[row][0]*pair[0] + matrix->cell[row][1]*pair[1];
}

static double predicted(const Model *m, int i, const Sample *s)
{
    return component(&m->a, i, s->x) + component(&m->k, i, s->z);
}

static void stimulate(Scenario mode, bool probe, Sample trace[STEPS], int step)
{
    const double initial[CHANNELS] = {0.1, -0.2};
    const double *state = step ? trace[step-1].next : initial;
    Model model = model_for(mode);
        Sample *s = &trace[step];
        double received[CHANNELS];
        s->has_probe = probe;
        for (int i = 0; i < CHANNELS; ++i) s->u[i] = (i == step);
        for (int i = 0; i < CHANNELS; ++i) {
            received[i] = component(&model.h, i, s->u);
            s->v[i] = probe ? received[i] : NAN;
        }
        for (int i = 0; i < CHANNELS; ++i) {
            s->z[i] = component(&model.s, i, received);
            s->x[i] = state[i];
        }
        for (int i = 0; i < CHANNELS; ++i) {
            s->next[i] = predicted(&model, i, s);
        }
}

void simulate(Scenario mode, bool probe, Sample trace[STEPS])
{
    for (int i = 0; i < STEPS; ++i) stimulate(mode, probe, trace, i);
}

Residuals measure(const Sample trace[STEPS])
{
    Residuals r = {0};
    bool complete = true;
    for (int step = 0; step < STEPS; ++step) {
        const Sample *s = &trace[step];
        complete = complete && s->has_probe;
        for (int i = 0; i < CHANNELS; ++i) {
            if (s->has_probe) {
                r.physical = fmax(r.physical, fabs(s->v[i] - s->u[i]));
                r.software = fmax(r.software, fabs(s->z[i] - s->v[i]));
            }
            double expected = predicted(&nominal, i, s);
            r.response = fmax(r.response, fabs(s->next[i] - expected) / nominal.k.cell[i][i]);
            r.end_to_end = fmax(r.end_to_end, fabs(s->z[i] - s->u[i]));
        }
    }
    if (!complete) r.physical = r.software = NAN;
    return r;
}

const double w1[HIDDEN][FEATURES] = {{1,0,0},{1,0,0},{0,1,0},{0,1,0},{0,0,1},{0,0,1}};
const double b1[HIDDEN] = {-0.2,-0.8,-0.2,-0.8,-0.2,-0.8};
#define OUTPUT_GAIN (1.0/0.6)
const double w2[FEATURES][HIDDEN] = {
    {OUTPUT_GAIN,-OUTPUT_GAIN,0,0,0,0}, {0,0,OUTPUT_GAIN,-OUTPUT_GAIN,0,0},
    {0,0,0,0,OUTPUT_GAIN,-OUTPUT_GAIN}
};

static double weighted(const double *weights, const double *values, int count, double bias)
{
    for (int i = 0; i < count; ++i)
        if (weights[i] != 0) bias += weights[i]*values[i];
    return bias;
}

void evaluate_network(const double inputs[FEATURES], double hidden[HIDDEN], double outputs[FEATURES])
{
    for (int i = 0; i < HIDDEN; ++i) {
        double sum = weighted(w1[i], inputs, FEATURES, b1[i]);
        hidden[i] = sum < 0 ? 0 : sum;
    }
    for (int i = 0; i < FEATURES; ++i) {
        double y = weighted(w2[i], hidden, HIDDEN, 0);
        outputs[i] = fabs(y-1) < 1e-12 ? 1 : y;
    }
}

double score(double d)
{
    double inputs[FEATURES] = {d, 0, 0}, hidden[HIDDEN], outputs[FEATURES];
    evaluate_network(inputs, hidden, outputs);
    return outputs[0];
}

const char *const check_names[CHECKS] = {"H · передача","S · назначение в ПО","K · аппаратный отклик","Сквозная · задание и выход ПО"};
const char *const verdict_names[] = {"Ожидает", "Пройдена", "Не пройдена", "Недостаточно данных"};

void reset_run(Run *run, Scenario scenario, bool probe)
{
    *run = (Run){.scenario = scenario, .probe = probe, .residuals = {NAN,NAN,NAN,NAN}};
}

void advance_run(Run *run)
{
    if (run->completed >= PROGRAM_STEPS) return;
    if (run->completed < STEPS) {
        stimulate(run->scenario, run->probe, run->trace, run->completed);
    } else {
        Residuals measured = measure(run->trace);
        int index = run->completed - STEPS;
        double values[] = {measured.physical, measured.software, measured.response, measured.end_to_end};
        double *record[] = {&run->residuals.physical, &run->residuals.software,
                            &run->residuals.response, &run->residuals.end_to_end};
        *record[index] = values[index];
        double result = score(values[index]);
        run->checks[index] = result == 0 ? PASSED : result == 1 ? FAILED : INCONCLUSIVE;
    }
    ++run->completed;
}

Verdict program_verdict(const Run *run)
{
    if (run->completed < PROGRAM_STEPS) return WAITING;
    Verdict result = PASSED;
    for (int i = 0; i < CHECKS; ++i) {
        if (run->checks[i] == FAILED) return FAILED;
        if (run->checks[i] == INCONCLUSIVE) result = INCONCLUSIVE;
    }
    return result;
}

void explain(const Sample trace[STEPS], Residuals r, ReportLine emit, void *ctx)
{
    char line[512];
    emit("Результат проверки", ctx);
    if (isnan(r.physical)) {
        emit(r.end_to_end > 0.8
            ? "На выходе ПО каналы перепутаны. Чтобы различить перестановку линий и ошибку ПО, повторите прогон с приёмным пробником."
            : "Логические каналы совпали с заданием. Без пробника одинаково выглядят штатная передача и две взаимно компенсирующиеся перестановки.", ctx);
    } else if (score(r.physical) == 1 && score(r.software) == 1) {
        emit("Каналы поменялись местами дважды. ПО восстановило исходный порядок, поэтому сквозная проверка пропустила бы обе перестановки.", ctx);
    } else if (score(r.physical) == 1) {
        emit("Перестановка видна уже на входе приёмника. ПО сохранило принятый порядок. Для различения схемы и монтажа сверьте соединения экземпляра с документацией.", ctx);
    } else if (score(r.software) == 1) {
        emit("На входе приёмника каналы идут в ожидаемом порядке. Перестановка появляется при программном назначении каналов.", ctx);
    } else {
        emit("Передача и программное назначение сохранили порядок каналов на обоих шагах.", ctx);
    }
    emit(score(r.response) == 1
        ? "Первый аппаратный канал потерял отклик на воздействие. Ниже можно сравнить расчётное и измеренное состояние."
        : "Аппаратный отклик соответствует расчёту по фактическому выходу ПО.", ctx);
    emit("", ctx);
    emit("Измерения по шагам", ctx);
    emit("В каждой паре слева указано значение канала 1, справа — канала 2.", ctx);
    for (int i = 0; i < STEPS; ++i) {
        const Sample *s = &trace[i];
        snprintf(line, sizeof line, "Шаг %d. Задание стенда (%.3g; %.3g)", i+1, s->u[0], s->u[1]);
        emit(line, ctx);
        if (s->has_probe)
            snprintf(line, sizeof line, "    Вход приёмника (%.3g; %.3g)", s->v[0], s->v[1]);
        else
            snprintf(line, sizeof line, "    Вход приёмника неизвестен — пробник отключён.");
        emit(line, ctx);
        snprintf(line, sizeof line, "    Выход ПО (%.3g; %.3g). Начальное состояние (%.4g; %.4g).",
                 s->z[0], s->z[1], s->x[0], s->x[1]);
        emit(line, ctx);
        snprintf(line, sizeof line, "    Следующее состояние по модели (%.4g; %.4g), измерено (%.4g; %.4g).",
                 predicted(&nominal, 0, s), predicted(&nominal, 1, s),
                 s->next[0], s->next[1]);
        emit(line, ctx);
    }
    emit("", ctx);
    emit("Оценки по границам", ctx);
    const char *names[] = {"Передача до приёмника", "Назначение каналов в ПО", "Аппаратный отклик"};
    double values[] = {r.physical, r.software, r.response};
    for (int i = 0; i < 3; ++i) {
        if (isnan(values[i]))
            snprintf(line, sizeof line, "%s — недостаточно измерений.", names[i]);
        else
            snprintf(line, sizeof line, "%s — невязка %.4g, оценка %.3g.", names[i], values[i], score(values[i]));
        emit(line, ctx);
    }
    snprintf(line, sizeof line, "Сквозная невязка между заданием и выходом ПО — %.4g.", r.end_to_end);
    emit(line, ctx);
    emit("Невязка — наибольшее расхождение по двум каналам и шагам. Для аппаратного отклика ошибка делится на штатное усиление канала. При невязке до 0,2 включительно оценка равна 0, от 0,8 — 1. Между порогами оценка растёт линейно.", ctx);
}

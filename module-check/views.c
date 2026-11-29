#include "views.h"
#include <math.h>
#include <stdio.h>

static void caption(GtkWidget *box, const char *text)
{
    GtkWidget *label = gtk_label_new(text);
    gtk_label_set_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    gtk_box_append(GTK_BOX(box), label);
}

static GtkGrid *table(GtkWidget *box, const char *const headings[], int count)
{
    GtkGrid *grid = GTK_GRID(gtk_grid_new());
    gtk_grid_set_column_spacing(grid, 15);
    gtk_grid_set_row_spacing(grid, 5);
    gtk_box_append(GTK_BOX(box), GTK_WIDGET(grid));
    for (int i = 0; i < count; ++i) {
        GtkWidget *label = gtk_label_new(headings[i]);
        gtk_widget_add_css_class(label, "heading");
        gtk_grid_attach(grid, label, i, 0, 1, 1);
    }
    return grid;
}

static void cell(GtkGrid *grid, int col, int row, const char *text)
{
    gtk_grid_attach(grid, gtk_label_new(text), col, row, 1, 1);
}

static void numeric(GtkGrid *grid, int col, int row, double value)
{
    char text[32];
    if (isnan(value)) cell(grid, col, row, "—");
    else {
        snprintf(text, sizeof text, "%.4g", value);
        cell(grid, col, row, text);
    }
}

GtkWidget *matrix_view(Scenario scenario)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    caption(box, "Соединения в имитаторе. Столбец — источник, строка — получатель. "
            "Коэффициент показывает вклад входа в выход. Изменённая ячейка содержит штатное значение → значение сценария.");
    const char *head[] = {"Получатель", "u₁","u₂","v₁","v₂","z₁","z₂","x₁","x₂"};
    GtkGrid *g = table(box, head, 9);
    const char *rows[] = {"v₁","v₂","z₁","z₂","x₁′","x₂′"};
    Model current = model_for(scenario), ref = model_for(NORMAL);
    const Matrix *blocks[3][4] = {{&current.h,NULL,NULL,NULL},{NULL,&current.s,NULL,NULL},
                                    {NULL,NULL,&current.k,&current.a}};
    const Matrix *normal[3][4] = {{&ref.h,NULL,NULL,NULL},{NULL,&ref.s,NULL,NULL},
                                    {NULL,NULL,&ref.k,&ref.a}};
    for (int row = 0; row < 6; ++row) {
        cell(g, 0, row+1, rows[row]);
        for (int col = 0; col < 8; ++col) {
            const Matrix *m = blocks[row/2][col/2];
            if (!m) { cell(g, col+1, row+1, "·"); continue; }
            double val = m->cell[row%2][col%2];
            double base = normal[row/2][col/2]->cell[row%2][col%2];
            if (val == base) numeric(g, col+1, row+1, val);
            else {
                char text[48];
                snprintf(text, sizeof text, "%.3g → %.3g", base, val);
                cell(g, col+1, row+1, text);
            }
        }
    }
    caption(box, "H: u → v — соединения от стенда до приёмника.\n"
            "S: v → z — назначение принятых сигналов в ПО.\n"
            "K: z → x′ — отклик на новое воздействие.\n"
            "A: x → x′ — сохранение предыдущего состояния.");
    caption(box, "Порядок расчёта: v = Hu, затем z = Sv, затем x′ = Ax + Kz. "
            "Точка отмечает нулевой блок. Индексы 1 и 2 обозначают каналы. "
            "Матрицы заданы генератору сценария. Диагностике доступны только измерения и штатная модель.");
    return box;
}

GtkWidget *network_view(Residuals r)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    double d[] = {r.physical,r.software,r.response}, hidden[HIDDEN], y[FEATURES];
    evaluate_network(d, hidden, y);
    const char *roles[] = {"H · передача","S · ПО","K · отклик"};
    caption(box, "Сеть 3 → 6 → 3 с заданными весами. Вход — максимальная невязка за два шага. "
            "Прочерк означает, что проверка ещё не выполнена или нет измерения.");
    const char *io[] = {"Граница","Вход d","Выход y"};
    GtkGrid *g = table(box, io, 3);
    for (int j = 0; j < FEATURES; ++j) {
        cell(g, 0, j+1, roles[j]); numeric(g, 1, j+1, d[j]); numeric(g, 2, j+1, y[j]);
    }
    caption(box, "Скрытый слой. Каждая строка — нейрон. h = max(0, W₁d + b₁).");
    const char *first[] = {"Нейрон","dH","dS","dK","Смещение b₁","Активация h"};
    g = table(box, first, 6);
    const char *units[] = {"h₁","h₂","h₃","h₄","h₅","h₆"};
    for (int i = 0; i < HIDDEN; ++i) {
        cell(g, 0, i+1, units[i]);
        for (int j = 0; j < FEATURES; ++j) numeric(g, j+1, i+1, w1[i][j]);
        numeric(g, 4, i+1, b1[i]); numeric(g, 5, i+1, hidden[i]);
    }
    caption(box, "Выходной слой. y = W₂h, смещения равны нулю. Ненулевые веса равны +1/0,6 и −1/0,6.");
    const char *second[] = {"Выход","h₁","h₂","h₃","h₄","h₅","h₆","Оценка y"};
    g = table(box, second, 8);
    for (int i = 0; i < FEATURES; ++i) {
        cell(g, 0, i+1, roles[i]);
        for (int j = 0; j < HIDDEN; ++j) numeric(g, j+1, i+1, w2[i][j]);
        numeric(g, 7, i+1, y[i]);
    }
    caption(box, "Оценка 1 означает выраженное расхождение на границе, 0 — попадание в нижнюю зону невязки. "
            "Оценки нескольких границ могут одновременно равняться 1.");
    return box;
}

static void graph_text(cairo_t *cr, double x, double y, const char *text, bool bold)
{
    PangoLayout *layout = pango_cairo_create_layout(cr);
    PangoFontDescription *font = pango_font_description_from_string(bold ? "Sans Bold 10" : "Sans 10");
    pango_layout_set_font_description(layout, font);
    pango_layout_set_text(layout, text, -1);
    cairo_set_source_rgb(cr, 0.08, 0.13, 0.18);
    cairo_move_to(cr, x, y);
    pango_cairo_show_layout(cr, layout);
    pango_font_description_free(font);
    g_object_unref(layout);
}

static void draw_graph(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data)
{
    (void)area; (void)width; (void)height;
    Run *run = data;
    cairo_set_source_rgb(cr, 0.97,0.98,0.99);
    cairo_paint(cr);
    graph_text(cr, 14, 10, "Измерения · шаг 1 / шаг 2", true);
    graph_text(cr, 460, 10, "Проверки за оба шага", true);
    const char *signals[] = {"u · задание","v · приёмник","z · выход ПО","x · до воздействия","x′ · после воздействия"};
    const int edges[][2] = {{0,0},{1,0},{1,1},{2,1},{2,2},{3,2},{4,2},{0,3},{2,3}};
    for (size_t i = 0; i < G_N_ELEMENTS(edges); ++i) {
        int from = edges[i][0], to = edges[i][1];
        double a = 70 + 65*from, b = 70 + 85*to + (from-2)*4;
        cairo_set_source_rgb(cr, 0.34,0.46,0.55);
        cairo_set_line_width(cr, 1.5);
        cairo_move_to(cr, 222, a);
        cairo_curve_to(cr, 310,a,365,b,453,b);
        cairo_stroke(cr);
        cairo_move_to(cr,453,b); cairo_line_to(cr,446,b-3); cairo_line_to(cr,446,b+3); cairo_fill(cr);
    }
    for (int i = 0; i < 5; ++i) {
        int top = 45+65*i;
        cairo_set_source_rgb(cr,0.87,0.92,0.96);
        cairo_rectangle(cr,12,top,210,50); cairo_fill(cr);
        graph_text(cr,19,top+3,signals[i],true);
        char text[96];
        const Sample *a = &run->trace[0], *b = &run->trace[1];
        const double *p[] = {a->u,a->v,a->z,a->x,a->next}, *q[] = {b->u,b->v,b->z,b->x,b->next};
        if (run->completed == 0) g_strlcpy(text,"ожидается воздействие",sizeof text);
        else if (i == 1 && !a->has_probe) g_strlcpy(text,"нет измерения",sizeof text);
        else if (run->completed == 1) snprintf(text,sizeof text,"(%.4g; %.4g) / —",p[i][0],p[i][1]);
        else snprintf(text,sizeof text,"(%.4g; %.4g) / (%.4g; %.4g)",p[i][0],p[i][1],q[i][0],q[i][1]);
        graph_text(cr,19,top+25,text,false);
    }
    Residuals r = run->residuals;
    double values[] = {r.physical,r.software,r.response,r.end_to_end};
    for (int i = 0; i < 4; ++i) {
        int top = 45+85*i;
        double value = values[i];
        Verdict verdict = run->checks[i];
        if (verdict == WAITING) cairo_set_source_rgb(cr,0.88,0.90,0.92);
        else if (verdict == INCONCLUSIVE) cairo_set_source_rgb(cr,1.0,0.92,0.72);
        else if (verdict == FAILED) cairo_set_source_rgb(cr,1.0,0.80,0.77);
        else cairo_set_source_rgb(cr,0.81,0.94,0.87);
        cairo_rectangle(cr,455,top,270,50); cairo_fill(cr);
        graph_text(cr,462,top+3,check_names[i],true);
        char text[96];
        if (isnan(value)) g_strlcpy(text,verdict_names[verdict],sizeof text);
        else snprintf(text,sizeof text,"%s · невязка %.4g",verdict_names[verdict],value);
        graph_text(cr,462,top+25,text,false);
    }
}

GtkWidget *check_graph(Run *run)
{
    GtkWidget *area = gtk_drawing_area_new();
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(area), 740);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), 365);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), draw_graph, run, NULL);
    return area;
}

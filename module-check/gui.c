#include "views.h"
#include <gtk/gtk.h>

typedef struct {
    GtkDropDown *scenario;
    GtkCheckButton *probe;
    GtkTextBuffer *report;
    Run run;
    GtkWidget *graph;
    GtkScrolledWindow *matrices, *network;
    GtkWidget *start, *step;
    GtkLabel *progress;
    guint timer;
} Controls;

static void append_line(const char *line, void *context)
{
    GString *text = context;
    g_string_append(text, line);
    g_string_append_c(text, '\n');
}

static void refresh(Controls *ui)
{
    Run *run = &ui->run;
    gtk_widget_queue_draw(ui->graph);
    gtk_scrolled_window_set_child(ui->network, network_view(ui->run.residuals));
    GString *text = g_string_new(NULL);
    int passed = 0, failed = 0, unknown = 0;
    for (int i = 0; i < CHECKS; ++i) {
        passed += run->checks[i] == PASSED;
        failed += run->checks[i] == FAILED;
        unknown += run->checks[i] == INCONCLUSIVE;
        g_string_append_printf(text,"%s — %s\n",check_names[i],verdict_names[run->checks[i]]);
    }
    char summary[256];
    if (run->completed == PROGRAM_STEPS) {
        g_snprintf(summary,sizeof summary,"Программа: %s. Пройдено: %d из %d. Не пройдено: %d. Недостаточно данных: %d.",
                   verdict_names[program_verdict(run)],passed,CHECKS,failed,unknown);
        g_string_append_c(text,'\n');
        explain(run->trace, run->residuals, append_line, text);
    } else {
        const char *stimuli[] = {"Подать сигнал в канал 1", "Подать сигнал в канал 2"};
        const char *next = run->completed < STEPS ? stimuli[run->completed] : check_names[run->completed-STEPS];
        g_snprintf(summary,sizeof summary,"Этапов выполнено: %d из %d. Далее: %s.",run->completed,PROGRAM_STEPS,next);
    }
    gtk_label_set_text(ui->progress,summary);
    gtk_widget_set_sensitive(ui->step,!ui->timer && run->completed < PROGRAM_STEPS);
    gtk_widget_set_sensitive(ui->start,!ui->timer && run->completed < PROGRAM_STEPS);
    gtk_text_buffer_set_text(ui->report, text->str, -1);
    g_string_free(text, TRUE);
}

static void stop_timer(Controls *ui)
{
    if (ui->timer) g_source_remove(ui->timer);
    ui->timer = 0;
}

static void dispose_controls(gpointer data)
{
    Controls *ui = data;
    stop_timer(ui);
    g_free(ui);
}

static void reset(Controls *ui)
{
    stop_timer(ui);
    Scenario scenario = (Scenario)gtk_drop_down_get_selected(ui->scenario);
    reset_run(&ui->run,scenario,gtk_check_button_get_active(ui->probe));
    gtk_scrolled_window_set_child(ui->matrices,matrix_view(scenario));
    refresh(ui);
}

static gboolean tick(gpointer data)
{
    Controls *ui = data;
    advance_run(&ui->run);
    gboolean more = ui->run.completed < PROGRAM_STEPS;
    if (!more) ui->timer = 0;
    refresh(ui);
    return more;
}

static void start_run(GtkButton *button, gpointer data)
{
    (void)button;
    Controls *ui = data;
    if (!ui->timer && ui->run.completed < PROGRAM_STEPS) {
        ui->timer = g_timeout_add(650,tick,ui);
        refresh(ui);
    }
}

static void single_step(GtkButton *button, gpointer data)
{
    (void)button;
    Controls *ui = data;
    advance_run(&ui->run);
    refresh(ui);
}

static void changed(GObject *object, GParamSpec *property, gpointer data)
{
    (void)object;
    (void)property;
    reset(data);
}

static void activate(GtkApplication *app, gpointer data)
{
    (void)data;
    GtkWindow *window = gtk_application_get_active_window(app);
    if (window) {
        gtk_window_present(window);
        return;
    }
    window = GTK_WINDOW(gtk_application_window_new(app));
    gtk_window_set_title(window, "Проверка двухканального модуля");
    gtk_window_set_default_size(window, 890, 700);
    Controls *ui = g_new0(Controls, 1);
    g_object_set_data_full(G_OBJECT(window), "controls", ui, dispose_controls);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_top(box, 16);
    gtk_widget_set_margin_bottom(box, 16);
    gtk_widget_set_margin_start(box, 16);
    gtk_widget_set_margin_end(box, 16);
    gtk_window_set_child(window, box);
    const char *labels[] = {"Штатная работа", "Перестановка физических линий",
        "Перестановка каналов в ПО", "Двойная перестановка", "Потеря аппаратного отклика", NULL};
    GtkWidget *label = gtk_label_new_with_mnemonic("_Сценарий испытания");
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(box), label);
    ui->scenario = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(labels));
    gtk_label_set_mnemonic_widget(GTK_LABEL(label), GTK_WIDGET(ui->scenario));
    gtk_drop_down_set_selected(ui->scenario, PHYSICAL_SWAP);
    gtk_box_append(GTK_BOX(box), GTK_WIDGET(ui->scenario));
    ui->probe = GTK_CHECK_BUTTON(gtk_check_button_new_with_label("Измерять сигнал на входе приёмника"));
    gtk_check_button_set_active(ui->probe, TRUE);
    gtk_box_append(GTK_BOX(box), GTK_WIDGET(ui->probe));
    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_box_append(GTK_BOX(box),actions);
    ui->start = gtk_button_new_with_label("Выполнить программу");
    gtk_widget_add_css_class(ui->start,"suggested-action");
    ui->step = gtk_button_new_with_label("Следующий шаг");
    GtkWidget *restart = gtk_button_new_with_label("Сбросить");
    gtk_box_append(GTK_BOX(actions),ui->start);
    gtk_box_append(GTK_BOX(actions),ui->step);
    gtk_box_append(GTK_BOX(actions),restart);
    g_signal_connect(ui->start,"clicked",G_CALLBACK(start_run),ui);
    g_signal_connect(ui->step,"clicked",G_CALLBACK(single_step),ui);
    g_signal_connect_swapped(restart,"clicked",G_CALLBACK(reset),ui);
    ui->progress = GTK_LABEL(gtk_label_new(NULL));
    gtk_label_set_wrap(ui->progress,TRUE);
    gtk_label_set_xalign(ui->progress,0);
    gtk_box_append(GTK_BOX(box),GTK_WIDGET(ui->progress));
    GtkWidget *tabs = gtk_notebook_new();
    gtk_widget_set_vexpand(tabs, TRUE);
    gtk_notebook_set_scrollable(GTK_NOTEBOOK(tabs), TRUE);
    gtk_box_append(GTK_BOX(box), tabs);
    const char *titles[] = {"Граф проверок","Матрицы связей","Нейросеть","Отчёт"};
    GtkWidget *pages[G_N_ELEMENTS(titles)];
    for (size_t i = 0; i < G_N_ELEMENTS(titles); ++i) {
        pages[i] = gtk_scrolled_window_new();
        gtk_widget_set_margin_top(pages[i], 10);
        gtk_widget_set_margin_start(pages[i], 10);
        gtk_widget_set_margin_end(pages[i], 10);
        gtk_notebook_append_page(GTK_NOTEBOOK(tabs),pages[i],gtk_label_new(titles[i]));
    }
    ui->graph = check_graph(&ui->run);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(pages[0]),ui->graph);
    ui->matrices = GTK_SCROLLED_WINDOW(pages[1]);
    ui->network = GTK_SCROLLED_WINDOW(pages[2]);
    GtkWidget *scroll = pages[3];
    GtkTextView *view = GTK_TEXT_VIEW(gtk_text_view_new());
    gtk_text_view_set_wrap_mode(view, GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_editable(view, FALSE);
    gtk_text_view_set_left_margin(view, 12);
    gtk_text_view_set_right_margin(view, 12);
    gtk_text_view_set_top_margin(view, 10);
    gtk_text_view_set_pixels_below_lines(view, 4);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), GTK_WIDGET(view));
    ui->report = gtk_text_view_get_buffer(view);
    g_signal_connect(ui->scenario, "notify::selected", G_CALLBACK(changed), ui);
    g_signal_connect(ui->probe, "notify::active", G_CALLBACK(changed), ui);
    reset(ui);
    gtk_window_present(window);
}

int main(int argc, char **argv)
{
    GtkApplication *app = gtk_application_new("org.example.ModuleCheck", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}

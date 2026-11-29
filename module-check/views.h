#ifndef MODULE_VIEWS_H
#define MODULE_VIEWS_H
#include "diagnostics.h"
#include <gtk/gtk.h>

GtkWidget *check_graph(Run *run);
GtkWidget *matrix_view(Scenario scenario);
GtkWidget *network_view(Residuals r);
#endif

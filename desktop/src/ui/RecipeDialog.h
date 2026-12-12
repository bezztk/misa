#ifndef DESKTOP_RECIPEDIALOG_H
#define DESKTOP_RECIPEDIALOG_H

#include "../models/Recipe.h"

class ApiClient;
class QWidget;

std::optional<int> showRecipeDialog(QWidget *parent, ApiClient &apiClient, RecipeDetails details = {});

#endif // DESKTOP_RECIPEDIALOG_H

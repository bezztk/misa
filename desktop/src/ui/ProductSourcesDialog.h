#pragma once

#include "../models/Product.h"

class ApiClient;
class QWidget;

bool showProductSourcesDialog(QWidget *parent, ApiClient &apiClient, int productId,
                              std::vector<ProductSource> sources);

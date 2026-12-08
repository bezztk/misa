#pragma once

#include "../models/Product.h"

#include <vector>

class ApiClient;
class QWidget;

bool showProductEditDialog(QWidget *parent, ApiClient &apiClient, ProductDetails details,
                           const std::vector<ProductCategory> &categories);

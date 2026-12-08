#pragma once

#include "../models/Product.h"

#include <vector>

class ApiClient;
class QWidget;

std::optional<ProductImportPreview> showProductLookupDialog(QWidget *parent, ApiClient &apiClient);
bool showProductEditDialog(QWidget *parent, ApiClient &apiClient, ProductImportPreview value,
                           const std::vector<ProductCategory> &categories);

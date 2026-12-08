#pragma once

#include "../models/Product.h"

#include <QHash>

QHash<int, QString> productCategoryPaths(const std::vector<ProductCategory> &categories);

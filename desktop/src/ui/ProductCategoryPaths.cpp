#include "ProductCategoryPaths.h"

#include <QStringList>

QHash<int, QString> productCategoryPaths(const std::vector<ProductCategory> &categories) {
    QHash<int, const ProductCategory *> byId;
    for (const auto &category : categories) {
        byId.insert(category.id, &category);
    }

    QHash<int, QString> paths;
    for (const auto &category : categories) {
        QStringList names;
        for (auto *current = &category; current; current = byId.value(current->parentId)) {
            names.prepend(current->name);
        }
        paths.insert(category.id, names.join(" › "));
    }
    return paths;
}

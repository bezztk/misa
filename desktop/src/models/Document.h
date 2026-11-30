#ifndef DESKTOP_DOCUMENT_H
#define DESKTOP_DOCUMENT_H

#include <QDateTime>
#include <QString>
#include <optional>

struct Document {
    int domainNodeId;
    QString content;
    std::optional<int> completenessLevelId{};
    std::optional<int> flashcardStatusId{};
    std::optional<int> verificationStatusId{};
    std::optional<int> verificationLevelId{};
};

struct DocumentVersion {
    int version;
    QString content;
    QDateTime capturedAt;
};

#endif // DESKTOP_DOCUMENT_H

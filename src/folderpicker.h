#pragma once

#include <QObject>
#include <QUrl>

// Asks the user for the library folder. Abstract so the tests can answer
// without a portal.
class FolderPicker : public QObject {
    Q_OBJECT

public:
    explicit FolderPicker(QObject *parent = nullptr) : QObject(parent) {}
    virtual ~FolderPicker() = default;

    virtual void chooseFolder(const QString &startIn) = 0;

signals:
    void folderSelected(const QUrl &url);
    void failed(const QString &message);
};

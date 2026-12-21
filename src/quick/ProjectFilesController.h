#pragma once
// QML singleton "ProjectFiles": missing sounds of the project, and the templates of the user
#include <QObject>
#include <QVariantList>

namespace halfstar {

class ProjectFilesController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList missing READ missing NOTIFY missingChanged)   // [{ name, folder }]
public:
    explicit ProjectFilesController(QObject* parent = nullptr);
    QVariantList missing() const;

    // Asks for a folder and looks there; the message says what was found
    Q_INVOKABLE QString searchFolder();
    // Asks for a name, then keeps the project as a template
    Q_INVOKABLE void saveAsTemplate();
    Q_INVOKABLE void removeTemplate(const QString& id);
    Q_INVOKABLE bool isUserTemplate(const QString& id) const;

signals:
    void missingChanged();
    void missingFound();        // a project was opened and some of its sounds are nowhere
    void templatesChanged();
};

} // namespace halfstar

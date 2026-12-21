#pragma once
// Project management UI: the start/home page (templates + project library),
// the project info dialog and the versions dialog.
#include "core/Project.h"
#include <QDialog>
#include <QWidget>

class QComboBox;
class QLineEdit;
class QListWidget;
class QLabel;
class QPushButton;
class QStackedWidget;

namespace halfstar {

class HomePage : public QWidget {
    Q_OBJECT
public:
    explicit HomePage(QWidget* parent = nullptr);
    void reload();
    void showNewProject();

signals:
    void openRequested(const QString& path);
    void createRequested(const QString& name, const QString& templateId);
    void closeRequested();

protected:
    void paintEvent(QPaintEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    void applyFilter();
    void showContextMenu(const QPoint& pos);
    QLineEdit* m_search;
    QComboBox* m_sort;
    QListWidget* m_list;
    QLabel* m_empty;
    QPushButton* m_close;
    QStackedWidget* m_pages;
    QListWidget* m_nav = nullptr;
};

// Name, tags, tempo, key and notes of a project (current or on disk)
class ProjectInfoDialog : public QDialog {
    Q_OBJECT
public:
    // path empty = the project currently open
    explicit ProjectInfoDialog(const QString& path, QWidget* parent = nullptr);
};

class VersionsDialog : public QDialog {
    Q_OBJECT
public:
    explicit VersionsDialog(QWidget* parent = nullptr);
signals:
    void restoreRequested(const QString& versionPath);
};

} // namespace halfstar

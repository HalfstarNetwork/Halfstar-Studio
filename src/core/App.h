#pragma once
// Contexte global de l'application : projet courant, moteur audio, historique
// d'annulation, sélection. Les panneaux s'abonnent à ses signaux.
#include "Project.h"
#include "audio/AudioEngine.h"

#include <QByteArray>
#include <QObject>
#include <QString>
#include <memory>
#include <vector>

namespace halfstar {

class App : public QObject {
    Q_OBJECT
public:
    static App& get();
    static void create();
    static void destroy();

    Project& project() { return m_project; }
    AudioEngine& engine() { return *m_engine; }

    // --- Sélection ---
    int currentPattern() const { return m_currentPattern; }
    void setCurrentPattern(int id);
    int selectedChannel() const { return m_selectedChannel; }
    void selectChannel(int id);
    int selectedTrack() const { return m_selectedTrack; }
    void selectTrack(int t);

    // --- Historique (annuler / rétablir) ---
    // Appelé après chaque modification terminée par l'utilisateur.
    void commit(const QString& label);
    bool canUndo() const { return m_undoIndex > 0; }
    bool canRedo() const { return m_undoIndex + 1 < int(m_history.size()); }
    void undo();
    void redo();

    // --- Fichiers ---
    QString projectPath() const { return m_path; }
    bool isModified() const { return m_modified; }
    void newProject(bool fromTemplate = true);
    bool openProject(const QString& path, QString* err);
    bool saveProject(const QString& path, QString* err);

    // Dossiers
    static QString userDir();       // Musique/Halfstar Studio
    static QString kitDir();        // sons de base générés
    static QString projectsDir();

    // Crée un clip d'automation pour ce paramètre dans l'arrangement
    int createAutomation(const QString& paramId);

    // Notifie l'interface + resynchronise le moteur
    void notifyChanged(bool structural = true);

signals:
    void projectChanged();          // tout peut avoir changé (rechargement, annulation...)
    void patternChanged(int id);
    void channelSelected(int id);
    void trackSelected(int t);
    void historyChanged();
    void titleChanged();
    void statusMessage(const QString& msg);

private:
    App();
    void restore(const QByteArray& snapshot);
    void resetHistory();

    Project m_project;
    std::unique_ptr<AudioEngine> m_engine;
    int m_currentPattern = 0;
    int m_selectedChannel = 0;
    int m_selectedTrack = 1;
    std::vector<std::pair<QString, QByteArray>> m_history;
    int m_undoIndex = -1;
    QString m_path;
    bool m_modified = false;
};

} // namespace halfstar

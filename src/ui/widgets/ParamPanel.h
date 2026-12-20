#pragma once
// Génère automatiquement les contrôles (boutons, listes, interrupteurs) d'un
// instrument ou d'un effet à partir de sa table de paramètres.
#include "core/Params.h"
#include <QList>
#include <QWidget>
#include <functional>

namespace halfstar {

class Knob;

class ParamPanel : public QWidget {
    Q_OBJECT
public:
    // prefix : ex. "ch/12/p/" ou "fx/3/40/" — l'indice du paramètre est ajouté
    ParamPanel(const std::vector<ParamInfo>& infos, const QString& prefix, QWidget* parent = nullptr);
    void refresh();

signals:
    void paramEdited(int index);

private:
    QList<std::function<void()>> m_refreshers;
};

} // namespace halfstar

#pragma once
// Builds the controls (knobs, lists, toggles) of an instrument or effect
// automatically from its parameter table.
#include "core/Params.h"
#include <QList>
#include <QWidget>
#include <functional>

namespace halfstar {

class Knob;

class ParamPanel : public QWidget {
    Q_OBJECT
public:
    // prefix: e.g. "ch/12/p/" or "fx/3/40/" — the parameter index is appended
    ParamPanel(const std::vector<ParamInfo>& infos, const QString& prefix, QWidget* parent = nullptr);
    void refresh();

signals:
    void paramEdited(int index);

private:
    QList<std::function<void()>> m_refreshers;
};

} // namespace halfstar

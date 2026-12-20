#pragma once
// Preset picker shown above an instrument or effect: factory and user presets,
// favorites (star), save the current sound, delete a user preset.
#include "core/Presets.h"
#include <QWidget>
#include <functional>

class QComboBox;
class QToolButton;

namespace halfstar {

class PresetBar : public QWidget {
    Q_OBJECT
public:
    using Getter = std::function<std::vector<float>()>;
    using Setter = std::function<void(const presets::Preset&)>;
    PresetBar(const QString& kind, Getter get, Setter set, QWidget* parent = nullptr);

private:
    void reload(const QString& select = {});
    const presets::Preset* current() const;
    void updateButtons();

    QString m_kind;
    Getter m_get;
    Setter m_set;
    QList<presets::Preset> m_list;
    QComboBox* m_combo;
    QToolButton* m_star;
    QToolButton* m_save;
    QToolButton* m_delete;
};

} // namespace halfstar

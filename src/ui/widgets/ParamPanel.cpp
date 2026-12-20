#include "ParamPanel.h"
#include "Knob.h"
#include "core/App.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMap>
#include <QVBoxLayout>
#include <QFrame>
#include "FlowLayout.h"

namespace halfstar {

ParamPanel::ParamPanel(const std::vector<ParamInfo>& infos, const QString& prefix, QWidget* parent) : QWidget(parent) {
    // Each group is a "module" (like a hardware device section); modules flow and wrap
    auto* root = new FlowLayout(this, 8, 8);
    root->setContentsMargins(0, 0, 0, 0);

    // Group by "group", keeping the order of appearance
    QStringList order;
    QMap<QString, QList<int>> groups;
    for (int i = 0; i < int(infos.size()); ++i) {
        const QString g = infos[size_t(i)].group.isEmpty() ? QStringLiteral("Settings") : infos[size_t(i)].group;
        if (!groups.contains(g)) order << g;
        groups[g].append(i);
    }
    for (const QString& g : order) {
        auto* module = new QFrame(this);
        module->setProperty("module", true);
        auto* ml = new QVBoxLayout(module);
        ml->setContentsMargins(10, 6, 10, 8);
        ml->setSpacing(6);
        auto* title = new QLabel(g.toUpper(), module);
        title->setProperty("moduleTitle", true);
        ml->addWidget(title);
        QWidget* host = module;
        QGridLayout* grid = new QGridLayout;
        grid->setHorizontalSpacing(6);
        grid->setVerticalSpacing(6);
        grid->setContentsMargins(0, 0, 0, 0);
        ml->addLayout(grid);
        ml->addStretch(1);
        root->addWidget(module);
        int col = 0, row = 0;
        const int perRow = 4;
        for (int idx : groups[g]) {
            const ParamInfo& info = infos[size_t(idx)];
            const QString id = prefix + QString::number(idx);
            if (info.kind == ParamKind::Choice) {
                auto* w = new QWidget(host);
                auto* l = new QVBoxLayout(w);
                l->setContentsMargins(0, 0, 0, 0);
                l->setSpacing(2);
                auto* lab = new QLabel(info.name, w);
                lab->setProperty("dim", true);
                auto* cb = new QComboBox(w);
                cb->addItems(info.choices);
                l->addWidget(lab);
                l->addWidget(cb);
                auto read = [cb, id] {
                    auto& p = App::get().project();
                    auto lk = p.lock();
                    ParamRef r = resolveParam(p, id);
                    if (r.valid() && cb->currentIndex() != int(*r.value)) {
                        QSignalBlocker b(cb);
                        cb->setCurrentIndex(int(*r.value));
                    }
                };
                read();
                m_refreshers.append(read);
                connect(cb, &QComboBox::currentIndexChanged, this, [this, id, idx, info](int v) {
                    {
                        auto& p = App::get().project();
                        auto lk = p.lock();
                        ParamRef r = resolveParam(p, id);
                        if (r.valid()) *r.value = float(v);
                    }
                    emit paramEdited(idx);
                    App::get().commit(info.name);
                });
                if (col + 2 > perRow) { col = 0; ++row; }
                grid->addWidget(w, row, col, 1, 2);
                col += 2;
            } else if (info.kind == ParamKind::Bool) {
                auto* cb = new QCheckBox(info.name, host);
                auto read = [cb, id] {
                    auto& p = App::get().project();
                    auto lk = p.lock();
                    ParamRef r = resolveParam(p, id);
                    if (r.valid()) { QSignalBlocker b(cb); cb->setChecked(*r.value >= 0.5f); }
                };
                read();
                m_refreshers.append(read);
                connect(cb, &QCheckBox::toggled, this, [this, id, idx, info](bool on) {
                    {
                        auto& p = App::get().project();
                        auto lk = p.lock();
                        ParamRef r = resolveParam(p, id);
                        if (r.valid()) *r.value = on ? 1.f : 0.f;
                    }
                    emit paramEdited(idx);
                    App::get().commit(info.name);
                });
                if (col + 2 > perRow) { col = 0; ++row; }
                grid->addWidget(cb, row, col, 1, 2);
                col += 2;
            } else {
                auto* k = new Knob(host);
                k->bind(id);
                m_refreshers.append([k] { k->refresh(); });
                connect(k, &Knob::valueChanged, this, [this, idx] { emit paramEdited(idx); });
                if (col >= perRow) { col = 0; ++row; }
                grid->addWidget(k, row, col, Qt::AlignHCenter | Qt::AlignTop);
                ++col;
            }
        }
    }
}

void ParamPanel::refresh() {
    for (auto& f : m_refreshers) f();
}

} // namespace halfstar

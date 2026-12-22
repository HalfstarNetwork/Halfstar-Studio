#include "SectionController.h"
#include "core/App.h"
#include "core/Section.h"

namespace halfstar {

SectionController::SectionController(QObject* parent) : QObject(parent) {
    connect(&App::get(), &App::projectChanged, this, &SectionController::changed);
}

QString SectionController::text() const {
    auto& p = App::get().project();
    auto g = p.lock();
    return section::text(p);
}

int SectionController::bars() const {
    auto& p = App::get().project();
    auto g = p.lock();
    return section::length(p) / p.barTicks();
}

void SectionController::step(int direction) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        auto& p = a.project();
        const int len = section::length(p);
        p.loopStart = std::max(0, p.loopStart + direction * len);
        p.loopEnd = p.loopStart + len;
    }
    emit a.projectChanged();
}

void SectionController::setBars(int bars) {
    auto& a = App::get();
    { auto g = a.project().lock(); a.project().loopEnd = a.project().loopStart + std::max(1, bars) * a.project().barTicks(); }
    emit a.projectChanged();
    a.commit(QStringLiteral("Loop section"));
}

} // namespace halfstar

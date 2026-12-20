#pragma once
#include <QDialog>

namespace halfstar {

// "Buy me a coffee" card shown at startup (can be disabled for good)
class SponsorDialog : public QDialog {
    Q_OBJECT
public:
    static constexpr const char* kSponsorUrl = "https://github.com/sponsors/oscar-soirey";
    explicit SponsorDialog(QWidget* parent = nullptr);
    static bool shouldShow();
    static void showIfNeeded(QWidget* parent);
};

} // namespace halfstar

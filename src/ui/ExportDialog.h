#pragma once
#include <QDialog>

class QCheckBox;
class QComboBox;
class QLineEdit;

namespace halfstar {

// Export de la prod : WAV, MP3 et/ou pistes séparées (stems) pour l'ingé son / le rappeur
class ExportDialog : public QDialog {
    Q_OBJECT
public:
    explicit ExportDialog(QWidget* parent = nullptr);

private:
    void run();
    QLineEdit* m_folder;
    QLineEdit* m_name;
    QCheckBox* m_wav;
    QCheckBox* m_mp3;
    QCheckBox* m_stems;
    QComboBox* m_bits;
    QComboBox* m_kbps;
};

} // namespace halfstar

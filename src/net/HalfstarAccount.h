#pragma once
// QML singleton "Account": the Halfstar account of the user (https://halfstar-app.com).
//
// Optional: nothing in Halfstar Studio needs it. It only shows a name and a picture for now. The user
// signs in and agrees in their browser, and can take the access back in the settings of Halfstar.
// Only the public profile is asked for, and nothing can be changed with it.
#include "OAuthAccount.h"

#include <QUrl>

namespace halfstar {

class HalfstarAccount : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(bool signingIn READ signingIn NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString initial READ initial NOTIFY changed)     // shown while there is no picture
    Q_PROPERTY(QUrl picture READ picture NOTIFY changed)        // round, on this computer; empty: none
    Q_PROPERTY(QString error READ error NOTIFY changed)         // of the last sign-in
public:
    // site, id: another service and another place to keep it, for the self-tests
    explicit HalfstarAccount(QObject* parent = nullptr, const QUrl& site = QUrl(QStringLiteral("https://halfstar-app.com")), const QString& id = QStringLiteral("halfstar"));

    bool connected() const { return m_connected; }
    bool signingIn() const { return m_signingIn; }
    QString name() const { return m_name; }
    QString initial() const;
    QUrl picture() const;
    QString error() const { return m_error; }

    Q_INVOKABLE void signIn();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void signOut();
    Q_INVOKABLE void openProfile() const;
    // Reads the name and the picture again. By itself: at most once a day, when the app starts
    void refresh(bool now = true);

signals:
    void changed();

private:
    void readPicture(const QUrl& url);
    void forget();
    void keep(const char* what, const QVariant& value) const;
    QVariant kept(const char* what) const;
    bool isOurs(const QUrl& url) const;     // an address of the site itself
    QString folder() const;

    QUrl m_site;
    QString m_id;
    OAuthAccount m_account;
    bool m_connected = false, m_signingIn = false;
    QString m_name, m_picture, m_error;
    int m_visit = 0;                        // answers that belong to an account that left are ignored
};

} // namespace halfstar

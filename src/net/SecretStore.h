#pragma once
// Tokens and keys of online accounts. On Windows they are encrypted for the current user
// (DPAPI); elsewhere they are kept in a file only the user can read.
#include <QString>

namespace halfstar::SecretStore {

QString read(const QString& key);
void write(const QString& key, const QString& value);   // empty: forget it

} // namespace halfstar::SecretStore

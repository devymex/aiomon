#pragma once
#include <QString>

namespace aiomon::services {
struct Credentials {
    QString key;
    QString revision;
};
bool validApiKey(const QString &key);
Credentials readCredentials(const QString &path, QString *error);
bool writeCredentials(const QString &path, Credentials &credentials, QString *error);
} // namespace aiomon::services

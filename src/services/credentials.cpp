#include "services/credentials.h"
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QUuid>
#ifndef Q_OS_WIN
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#include <wincrypt.h>
#endif

namespace aiomon::services {
bool validApiKey(const QString &key)
{
    if (key.size() > 4096) return false;
    for (const auto c : key) if (c.unicode() < 33 || c.unicode() > 126) return false;
    return true; // Empty means deliberately unconfigured.
}

Credentials readCredentials(const QString &path, QString *error)
{
    error->clear();
    QFile file(path);
    if (!file.exists()) return {};
    if (QFileInfo(path).isSymLink()) { *error = QStringLiteral("凭据文件不能为符号链接"); return {}; }
#ifndef Q_OS_WIN
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    struct stat info{};
    if (fd < 0 || ::fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != ::geteuid() || (info.st_mode & 0777) != 0600) {
        if (fd >= 0) ::close(fd);
        *error = QStringLiteral("凭据必须是当前用户拥有的普通文件，权限为 0600"); return {};
    }
    if (!file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) { ::close(fd); *error = QStringLiteral("无法读取凭据"); return {}; }
#else
    if (!file.open(QIODevice::ReadOnly)) { *error = QStringLiteral("无法读取凭据"); return {}; }
#endif
    if (file.size() > 32768) { *error = QStringLiteral("凭据过大"); return {}; }
    QByteArray bytes = file.readAll();
#ifdef Q_OS_WIN
    DATA_BLOB source{static_cast<DWORD>(bytes.size()), reinterpret_cast<BYTE *>(bytes.data())}, decoded{};
    if (!CryptUnprotectData(&source, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &decoded)) {
        *error = QStringLiteral("凭据只能由保存它的 Windows 用户解密"); return {};
    }
    bytes = QByteArray(reinterpret_cast<char *>(decoded.pbData), decoded.cbData);
    SecureZeroMemory(decoded.pbData, decoded.cbData);
    LocalFree(decoded.pbData);
#endif
    const auto document = QJsonDocument::fromJson(bytes);
    const auto object = document.object();
    Credentials result{object.value(QStringLiteral("key")).toString(), object.value(QStringLiteral("revision")).toString()};
    if (!document.isObject() || object.value(QStringLiteral("schemaVersion")).toDouble() != 1
        || !object.value(QStringLiteral("key")).isString() || !validApiKey(result.key)
        || result.revision.isEmpty() || result.revision.size() > 128) {
        *error = QStringLiteral("凭据格式或版本无效，未覆盖原文件"); return {};
    }
    return result;
}

bool writeCredentials(const QString &path, Credentials &credentials, QString *error)
{
    error->clear();
    if (!validApiKey(credentials.key)) { *error = QStringLiteral("API Key 不能包含空白、换行或非ASCII字符"); return false; }
    if (QFileInfo(path).isSymLink()) { *error = QStringLiteral("凭据文件不能为符号链接"); return false; }
    QLockFile lock(path + QStringLiteral(".lock"));
    if (!lock.tryLock()) { *error = QStringLiteral("凭据正由其他进程写入"); return false; }
    if (credentials.revision.isEmpty()) credentials.revision = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QByteArray bytes = QJsonDocument(QJsonObject{{QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("key"), credentials.key}, {QStringLiteral("revision"), credentials.revision}}).toJson();
#ifdef Q_OS_WIN
    DATA_BLOB source{static_cast<DWORD>(bytes.size()), reinterpret_cast<BYTE *>(bytes.data())}, encrypted{};
    if (!CryptProtectData(&source, L"Aiomon API credential", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &encrypted)) {
        *error = QStringLiteral("Windows 凭据加密失败"); return false;
    }
    bytes = QByteArray(reinterpret_cast<char *>(encrypted.pbData), encrypted.cbData);
    LocalFree(encrypted.pbData);
#endif
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
        || file.write(bytes) != bytes.size() || !file.commit()) {
        *error = QStringLiteral("凭据安全保存失败，未覆盖原文件"); return false;
    }
    return true;
}
} // namespace aiomon::services

#pragma once
#include <QByteArray>

namespace patch {
constexpr int limit = 32*1024*1024;
constexpr int dsLimit = 512*1024*1024;
quint32 crc(QByteArrayView bytes);
QByteArray apply(const QByteArray& source, const QByteArray& patch, bool ds = false);
}

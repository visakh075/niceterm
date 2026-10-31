#include "TotpGenerator.h"
#include <QMessageAuthenticationCode>
#include <QCryptographicHash>
#include <QDateTime>
#include <cmath>

namespace NiceTerm {

static const char s_base32Chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";

QByteArray TotpGenerator::base32Decode(const QString& base32) {
    QString clean = base32.trimmed().toUpper().remove(' ').remove('-').remove('=');
    if (clean.isEmpty()) return QByteArray();

    QByteArray result;
    int buffer = 0;
    int bitsLeft = 0;

    for (int i = 0; i < clean.length(); ++i) {
        char ch = clean[i].toLatin1();
        const char* p = strchr(s_base32Chars, ch);
        if (!p) return QByteArray(); // Invalid char

        int val = p - s_base32Chars;
        buffer = (buffer << 5) | val;
        bitsLeft += 5;

        if (bitsLeft >= 8) {
            bitsLeft -= 8;
            result.append(static_cast<char>((buffer >> bitsLeft) & 0xFF));
        }
    }

    return result;
}

bool TotpGenerator::isValidBase32(const QString& base32Secret) {
    QByteArray decoded = base32Decode(base32Secret);
    return !decoded.isEmpty();
}

QString TotpGenerator::generateTotp(const QString& base32Secret, qint64 timeSecs, int digits, int period) {
    QByteArray key = base32Decode(base32Secret);
    if (key.isEmpty()) {
        return QString();
    }

    if (timeSecs <= 0) {
        timeSecs = QDateTime::currentSecsSinceEpoch();
    }

    quint64 timeStep = timeSecs / period;

    QByteArray msg(8, 0);
    for (int i = 7; i >= 0; --i) {
        msg[i] = static_cast<char>(timeStep & 0xFF);
        timeStep >>= 8;
    }

    QByteArray hmac = QMessageAuthenticationCode::hash(msg, key, QCryptographicHash::Sha1);
    if (hmac.size() < 20) return QString();

    int offset = hmac[hmac.size() - 1] & 0x0F;
    quint32 code = ((hmac[offset] & 0x7F) << 24) |
                   ((hmac[offset + 1] & 0xFF) << 16) |
                   ((hmac[offset + 2] & 0xFF) << 8) |
                   (hmac[offset + 3] & 0xFF);

    quint32 modulo = static_cast<quint32>(std::pow(10, digits));
    code = code % modulo;

    return QString("%1").arg(code, digits, 10, QChar('0'));
}

int TotpGenerator::secondsRemaining(int period) {
    qint64 now = QDateTime::currentSecsSinceEpoch();
    return period - (now % period);
}

} // namespace NiceTerm


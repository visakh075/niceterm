#ifndef NICETERM_TOTPGENERATOR_H
#define NICETERM_TOTPGENERATOR_H

#include <QString>
#include <QByteArray>

namespace NiceTerm {

class TotpGenerator {
public:
    static QString generateTotp(const QString& base32Secret, qint64 timeSecs = 0, int digits = 6, int period = 30);
    static int secondsRemaining(int period = 30);
    static bool isValidBase32(const QString& base32Secret);
    static QByteArray base32Decode(const QString& base32);
};

} // namespace NiceTerm

#endif // NICETERM_TOTPGENERATOR_H


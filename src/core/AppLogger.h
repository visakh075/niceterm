#ifndef NICETERM_APPLOGGER_H
#define NICETERM_APPLOGGER_H

#include <QString>

namespace NiceTerm {

class AppLogger {
public:
    static void install(const QString& logFilePath = QString());
    static QString logFilePath();
};

} // namespace NiceTerm

#endif // NICETERM_APPLOGGER_H

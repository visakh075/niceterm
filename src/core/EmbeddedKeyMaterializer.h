#ifndef NICETERM_EMBEDDEDKEYMATERIALIZER_H
#define NICETERM_EMBEDDEDKEYMATERIALIZER_H

#include <QObject>
#include <QString>
#include "EmbeddedKeyConfig.h"

namespace NiceTerm {

/**
 * @brief Securely materializes an EmbeddedKeyConfig into a 0600 temporary file
 *        (preferring RAM-backed tmpfs / RuntimeLocation) and wipes + removes it
 *        on cleanup() or destruction.
 */
class EmbeddedKeyMaterializer : public QObject {
    Q_OBJECT
public:
    explicit EmbeddedKeyMaterializer(QObject* parent = nullptr);
    ~EmbeddedKeyMaterializer() override;

    bool materialize(const EmbeddedKeyConfig& keyConfig,
                     const QString& vaultPassphrase = QString(),
                     QString* errorOut = nullptr);

    QString tempKeyPath() const { return m_tempKeyPath; }
    bool isMaterialized() const { return !m_tempKeyPath.isEmpty(); }

public slots:
    void cleanup();

private:
    QString m_tempKeyPath;
};

} // namespace NiceTerm

#endif // NICETERM_EMBEDDEDKEYMATERIALIZER_H

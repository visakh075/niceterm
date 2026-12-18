#ifndef NICETERM_PROXYJUMPRESOLVER_H
#define NICETERM_PROXYJUMPRESOLVER_H

#include <QObject>
#include <QString>
#include <QList>
#include "SessionConfig.h"

namespace NiceTerm {

class EmbeddedKeyMaterializer;

/**
 * @brief Resolves ProxyJump hops against NiceTerm's saved sessions (with embedded
 *        Vault keys) first, generating an ephemeral 0600 SSH config (-F) so
 *        NiceTerm's session settings take priority over OS ~/.ssh/config.
 */
class ProxyJumpResolver : public QObject {
    Q_OBJECT
public:
    explicit ProxyJumpResolver(QObject* parent = nullptr);
    ~ProxyJumpResolver() override;

    bool resolve(const SessionConfig& targetConfig,
                 const QList<SessionConfig>& allSessions,
                 const QString& vaultPassphrase,
                 QString* errorOut = nullptr);

    QString resolvedJumpArg() const { return m_resolvedJumpArg; }
    QString tempConfigPath() const { return m_tempConfigPath; }
    bool hasTempConfig() const { return !m_tempConfigPath.isEmpty(); }

public slots:
    void cleanup();

private:
    QString m_resolvedJumpArg;
    QString m_tempConfigPath;
    QList<EmbeddedKeyMaterializer*> m_materializers;
};

} // namespace NiceTerm

#endif // NICETERM_PROXYJUMPRESOLVER_H

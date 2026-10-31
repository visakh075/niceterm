#include <QCoreApplication>
#include <QTest>
#include "../src/core/TotpGenerator.h"

using namespace NiceTerm;

class TestTotp : public QObject {
    Q_OBJECT
private slots:
    void testBase32Decoding() {
        // Base32 for "Hello!" is "JBSWY3DPEE======"
        QByteArray decoded = TotpGenerator::base32Decode("JBSWY3DPEE======");
        QCOMPARE(QString::fromUtf8(decoded), QString("Hello!"));

        // Whitespace and lower case
        QByteArray decoded2 = TotpGenerator::base32Decode("jbsw y3dp ee");
        QCOMPARE(QString::fromUtf8(decoded2), QString("Hello!"));
    }

    void testRfc6238TestVectors() {
        // RFC 6238 test secret "12345678901234567890" in Base32:
        // "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ"
        QString rfcSecret = "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ";

        // T0 = 59s -> timeStep = 1 -> RFC code 287082
        QCOMPARE(TotpGenerator::generateTotp(rfcSecret, 59), QString("287082"));

        // T = 1111111109 -> RFC code 081804
        QCOMPARE(TotpGenerator::generateTotp(rfcSecret, 1111111109), QString("081804"));

        // T = 1111111111 -> RFC code 050471
        QCOMPARE(TotpGenerator::generateTotp(rfcSecret, 1111111111), QString("050471"));

        // T = 1234567890 -> RFC code 005924
        QCOMPARE(TotpGenerator::generateTotp(rfcSecret, 1234567890), QString("005924"));

        // T = 2000000000 -> RFC code 279037
        QCOMPARE(TotpGenerator::generateTotp(rfcSecret, 2000000000), QString("279037"));
    }

    void testRemainingSeconds() {
        int rem = TotpGenerator::secondsRemaining(30);
        QVERIFY(rem >= 1 && rem <= 30);
    }
};

QTEST_MAIN(TestTotp)
#include "test_totp.moc"


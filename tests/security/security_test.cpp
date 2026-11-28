#include "support/test_framework.hpp"

#include "crypto/win_secret.hpp"
#include "net/identity.hpp"
#include "net/policy.hpp"
#include "storage/safe_file.hpp"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

int main(int, char**) {
    return tortor::test::runAll();
}

#ifdef Q_OS_WIN
#include <windows.h>
// Qt's Windows build may request the GUI subsystem for test executables.
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return main(__argc, __argv);
}
#endif

TEST(SecurityPolicy, BlocksSensitiveAddresses) {
    EXPECT_FALSE(tortor::net::isPublicAddress(QStringLiteral("127.0.0.1")));
    EXPECT_FALSE(tortor::net::isPublicAddress(QStringLiteral("10.1.2.3")));
    EXPECT_FALSE(tortor::net::isPublicAddress(QStringLiteral("192.168.1.1")));
    EXPECT_FALSE(tortor::net::isPublicAddress(QStringLiteral("169.254.1.1")));
    EXPECT_FALSE(tortor::net::isPublicAddress(QStringLiteral("224.0.0.1")));
    EXPECT_FALSE(tortor::net::isPublicAddress(QStringLiteral("0.0.0.0")));
    EXPECT_FALSE(tortor::net::isPublicAddress(QStringLiteral("::1")));
    EXPECT_FALSE(tortor::net::isPublicAddress(QStringLiteral("::ffff:127.0.0.1")));
}

TEST(SecurityPolicy, AllowsPublicAddressesAndHostnames) {
    EXPECT_TRUE(tortor::net::isPublicAddress(QStringLiteral("8.8.8.8")));
    EXPECT_TRUE(tortor::net::isPublicAddress(QStringLiteral("tracker.example.org")));
    EXPECT_FALSE(tortor::net::isPublicResolvedAddress(QStringLiteral("not-resolved.example")));
}

TEST(SecurityIdentity, PeerIdIsTwentyRandomBytesWithoutPrefix) {
    const QByteArray first = tortor::net::randomPeerId();
    const QByteArray second = tortor::net::randomPeerId();
    EXPECT_EQ(first.size(), 20);
    EXPECT_EQ(second.size(), 20);
    EXPECT_NE(first, second);
    EXPECT_FALSE(first.startsWith("-TT"));
}

TEST(SecuritySecret, ProtectionRoundTripAndLegacyMigration) {
    const QByteArray secret("socks5-password-123");
    const QString stored = tortor::crypto::protectSecret(secret);
    EXPECT_TRUE(stored != QString::fromUtf8(secret));
    EXPECT_FALSE(stored.contains(QStringLiteral("socks5-password")));
    EXPECT_EQ(tortor::crypto::unprotectSecret(stored), secret);
    // Legacy plaintext values must still load.
    EXPECT_EQ(tortor::crypto::unprotectSecret(QString::fromUtf8(secret)), secret);
}

TEST(SecurityStorage, ConfinedWriteAndOutsidePathRejection) {
    QTemporaryDir root;
    EXPECT_TRUE(root.isValid());
    const QString inside = QDir(root.path()).filePath(QStringLiteral("sub/file.bin"));
    QDir().mkpath(QFileInfo(inside).absolutePath());

    QString error;
    EXPECT_TRUE(tortor::storage::preallocateConfined(root.path(), inside, 128, &error));
    EXPECT_TRUE(tortor::storage::writeConfined(root.path(), inside, 0, QByteArray("hello"), &error));
    QFile file(inside);
    EXPECT_TRUE(file.open(QIODevice::ReadOnly));
    EXPECT_EQ(file.read(5), QByteArray("hello"));

    const QString outside = QDir(root.path()).filePath(QStringLiteral("../outside.bin"));
    error.clear();
    EXPECT_FALSE(tortor::storage::writeConfined(root.path(), outside, 0, QByteArray("x"), &error));
}

// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <qt/test/uritests.h>

#include <qt/guiutil.h>
#include <qt/bitcoinunits.h>
#include <qt/paymentserver.h>
#include <qt/walletmodel.h>

#include <QCoreApplication>
#include <QDataStream>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTimer>
#include <QUrl>

void URITests::uriTests()
{
    SendCoinsRecipient rv;
    QUrl uri;
    const QString regtest_address{"bcrt1qmevj8zfx0wdvp05cqwkmr6mxkfx60yezwjksmt"};
    const QString factor_uri{QString{"factor:"} + regtest_address + "?amount=1.25&label=FACTOR"};
    QVERIFY(!GUIUtil::parseBitcoinURI(QString{"bitcoin:"} + regtest_address + "?amount=1.25", &rv));
    QVERIFY(!GUIUtil::parseBitcoinURI(QString{"factor://"} + regtest_address, &rv));
    QVERIFY(GUIUtil::parseBitcoinURI(factor_uri, &rv));
    QCOMPARE(rv.address, regtest_address);
    QCOMPARE(rv.amount, 125'000'000);
    QCOMPARE(rv.label, QString{"FACTOR"});
    const QString formatted{GUIUtil::formatBitcoinURI(rv)};
    QCOMPARE(formatted, QString{"factor:"} + regtest_address.toUpper() + "?amount=1.25000000&label=FACTOR");
    SendCoinsRecipient roundtrip;
    QVERIFY(GUIUtil::parseBitcoinURI(formatted, &roundtrip));
    QCOMPARE(roundtrip.address, regtest_address.toUpper());
    QCOMPARE(roundtrip.amount, rv.amount);

    CAmount max_amount{};
    QVERIFY(BitcoinUnits::parse(BitcoinUnit::BTC, "46116860184.00000000", &max_amount));
    QCOMPARE(max_amount, MAX_MONEY);
    QCOMPARE(BitcoinUnits::format(BitcoinUnit::BTC, max_amount, false, BitcoinUnits::SeparatorStyle::NEVER),
             QString{"46116860184.00000000"});
    uri.setUrl(QString("factor:175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W?req-dontexist="));
    QVERIFY(!GUIUtil::parseBitcoinURI(uri, &rv));

    uri.setUrl(QString("factor:175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W?dontexist="));
    QVERIFY(GUIUtil::parseBitcoinURI(uri, &rv));
    QVERIFY(rv.address == QString("175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W"));
    QVERIFY(rv.label == QString());
    QVERIFY(rv.amount == 0);

    uri.setUrl(QString("factor:175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W?label=Wikipedia Example Address"));
    QVERIFY(GUIUtil::parseBitcoinURI(uri, &rv));
    QVERIFY(rv.address == QString("175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W"));
    QVERIFY(rv.label == QString("Wikipedia Example Address"));
    QVERIFY(rv.amount == 0);

    uri.setUrl(QString("factor:175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W?amount=0.001"));
    QVERIFY(GUIUtil::parseBitcoinURI(uri, &rv));
    QVERIFY(rv.address == QString("175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W"));
    QVERIFY(rv.label == QString());
    QVERIFY(rv.amount == 100000);

    uri.setUrl(QString("factor:175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W?amount=1.001"));
    QVERIFY(GUIUtil::parseBitcoinURI(uri, &rv));
    QVERIFY(rv.address == QString("175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W"));
    QVERIFY(rv.label == QString());
    QVERIFY(rv.amount == 100100000);

    uri.setUrl(QString("factor:175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W?amount=100&label=Wikipedia Example"));
    QVERIFY(GUIUtil::parseBitcoinURI(uri, &rv));
    QVERIFY(rv.address == QString("175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W"));
    QVERIFY(rv.amount == 10000000000LL);
    QVERIFY(rv.label == QString("Wikipedia Example"));

    uri.setUrl(QString("factor:175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W?message=Wikipedia Example Address"));
    QVERIFY(GUIUtil::parseBitcoinURI(uri, &rv));
    QVERIFY(rv.address == QString("175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W"));
    QVERIFY(rv.label == QString());

    QVERIFY(GUIUtil::parseBitcoinURI("factor:175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W?message=Wikipedia Example Address", &rv));
    QVERIFY(rv.address == QString("175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W"));
    QVERIFY(rv.label == QString());

    uri.setUrl(QString("factor:175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W?req-message=Wikipedia Example Address"));
    QVERIFY(GUIUtil::parseBitcoinURI(uri, &rv));

    // Commas in amounts are not allowed.
    uri.setUrl(QString("factor:175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W?amount=1,000&label=Wikipedia Example"));
    QVERIFY(!GUIUtil::parseBitcoinURI(uri, &rv));

    uri.setUrl(QString("factor:175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W?amount=1,000.0&label=Wikipedia Example"));
    QVERIFY(!GUIUtil::parseBitcoinURI(uri, &rv));

    // There are two amount specifications. The last value wins.
    uri.setUrl(QString("factor:175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W?amount=100&amount=200&label=Wikipedia Example"));
    QVERIFY(GUIUtil::parseBitcoinURI(uri, &rv));
    QVERIFY(rv.address == QString("175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W"));
    QVERIFY(rv.amount == 20000000000LL);
    QVERIFY(rv.label == QString("Wikipedia Example"));

    // The first amount value is correct. However, the second amount value is not valid. Hence, the URI is not valid.
    uri.setUrl(QString("factor:175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W?amount=100&amount=1,000&label=Wikipedia Example"));
    QVERIFY(!GUIUtil::parseBitcoinURI(uri, &rv));

    // Test label containing a question mark ('?').
    uri.setUrl(QString("factor:175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W?amount=100&label=?"));
    QVERIFY(GUIUtil::parseBitcoinURI(uri, &rv));
    QVERIFY(rv.address == QString("175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W"));
    QVERIFY(rv.amount == 10000000000LL);
    QVERIFY(rv.label == QString("?"));

    // Escape sequences are not supported.
    uri.setUrl(QString("factor:175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W?amount=100&label=%3F"));
    QVERIFY(GUIUtil::parseBitcoinURI(uri, &rv));
    QVERIFY(rv.address == QString("175tWpb8K1S7NmH4Zx6rewF9WQrcZv245W"));
    QVERIFY(rv.amount == 10000000000LL);
    QVERIFY(rv.label == QString("%3F"));

    PaymentServer server(nullptr);
    QLocalServer* listener = server.findChild<QLocalServer*>();
    QVERIFY(listener);
    QVERIFY(listener->isListening());
    server.uiReady();
    int received_count{0};
    QString received_address;
    connect(&server, &PaymentServer::receivedPaymentRequest, &server, [&](const SendCoinsRecipient& recipient) {
        ++received_count;
        received_address = recipient.address;
    });

    QByteArray frame;
    QDataStream out(&frame, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_4_0);
    out << factor_uri;

    QLocalSocket idle;
    idle.connectToServer(listener->serverName());
    QTRY_COMPARE_WITH_TIMEOUT(idle.state(), QLocalSocket::ConnectedState, 1000);
    bool responsive{false};
    QTimer::singleShot(0, &server, [&] { responsive = true; });
    QTRY_VERIFY_WITH_TIMEOUT(responsive, 1000);
    QCOMPARE(received_count, 0);
    idle.abort();

    QLocalSocket partial;
    partial.connectToServer(listener->serverName());
    QTRY_COMPARE_WITH_TIMEOUT(partial.state(), QLocalSocket::ConnectedState, 1000);
    QCOMPARE(partial.write(frame.left(2)), 2LL);
    partial.flush();
    partial.disconnectFromServer();
    QCoreApplication::processEvents();
    QCOMPARE(received_count, 0);

    QLocalSocket valid;
    valid.connectToServer(listener->serverName());
    QTRY_COMPARE_WITH_TIMEOUT(valid.state(), QLocalSocket::ConnectedState, 1000);
    QCOMPARE(valid.write(frame.left(2)), 2LL);
    valid.flush();
    QCoreApplication::processEvents();
    QCOMPARE(received_count, 0);
    QCOMPARE(valid.write(frame.mid(2, 3)), 3LL);
    valid.flush();
    QCoreApplication::processEvents();
    QCOMPARE(received_count, 0);
    QCOMPARE(valid.write(frame.mid(5)), static_cast<qint64>(frame.size() - 5));
    valid.flush();
    QTRY_COMPARE_WITH_TIMEOUT(received_count, 1, 1000);
    QCOMPARE(received_address, regtest_address);

    QLocalSocket oversized;
    oversized.connectToServer(listener->serverName());
    QTRY_COMPARE_WITH_TIMEOUT(oversized.state(), QLocalSocket::ConnectedState, 1000);
    QByteArray oversized_frame;
    QDataStream oversized_out(&oversized_frame, QIODevice::WriteOnly);
    oversized_out.setVersion(QDataStream::Qt_4_0);
    oversized_out << quint32(64 * 1024);
    QCOMPARE(oversized.write(oversized_frame), static_cast<qint64>(oversized_frame.size()));
    oversized.flush();
    QTRY_COMPARE_WITH_TIMEOUT(oversized.state(), QLocalSocket::UnconnectedState, 1000);
    QCOMPARE(received_count, 1);
}

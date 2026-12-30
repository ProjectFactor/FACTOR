// Copyright (c) 2011-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <qt/paymentserver.h>

#include <qt/bitcoinunits.h>
#include <qt/guiutil.h>
#include <qt/optionsmodel.h>

#include <chainparams.h>
#include <common/args.h>
#include <interfaces/node.h>
#include <key_io.h>
#include <node/interface_ui.h>
#include <policy/policy.h>
#include <wallet/wallet.h>

#include <cstdlib>
#include <memory>

#include <QApplication>
#include <QByteArray>
#include <QDataStream>
#include <QDebug>
#include <QFile>
#include <QFileOpenEvent>
#include <QHash>
#include <QList>
#include <QLocalServer>
#include <QLocalSocket>
#include <QStringList>
#include <QTimer>
#include <QUrlQuery>

const int BITCOIN_IPC_CONNECT_TIMEOUT = 1000; // milliseconds
const QString FACTOR_URI_PREFIX("factor:");
static constexpr qint64 MAX_URI_IPC_BYTES = 64 * 1024;
static constexpr int URI_IPC_READ_TIMEOUT = 10 * 1000; // milliseconds

//
// Create a name that is unique for:
//  testnet / non-testnet
//  data directory
//
static QString ipcServerName()
{
    QString name("FactorQt");

    // Append a simple hash of the datadir
    // Note that gArgs.GetDataDirNet() returns a different path
    // for -testnet versus main net
    QString ddir(GUIUtil::PathToQString(gArgs.GetDataDirNet()));
    name.append(QString::number(qHash(ddir)));

    return name;
}

//
// We store payment URIs and requests received before
// the main GUI window is up and ready to ask the user
// to send payment.

static QSet<QString> savedPaymentRequests;

//
// Sending to the server is done synchronously, at startup.
// If the server isn't already running, startup continues,
// and the items in savedPaymentRequest will be handled
// when uiReady() is called.
//
// Warning: ipcSendCommandLine() is called early in init,
// so don't use "Q_EMIT message()", but "QMessageBox::"!
//
void PaymentServer::ipcParseCommandLine(int argc, char* argv[])
{
    for (int i = 1; i < argc; i++)
    {
        QString arg(argv[i]);
        if (arg.startsWith("-")) continue;

        if (arg.startsWith(FACTOR_URI_PREFIX, Qt::CaseInsensitive))
        {
            savedPaymentRequests.insert(arg);
        }
    }
}

//
// Sending to the server is done synchronously, at startup.
// If the server isn't already running, startup continues,
// and the items in savedPaymentRequest will be handled
// when uiReady() is called.
//
bool PaymentServer::ipcSendCommandLine()
{
    bool fResult = false;
    for (const QString& r : savedPaymentRequests)
    {
        QLocalSocket* socket = new QLocalSocket();
        socket->connectToServer(ipcServerName(), QIODevice::WriteOnly);
        if (!socket->waitForConnected(BITCOIN_IPC_CONNECT_TIMEOUT))
        {
            delete socket;
            socket = nullptr;
            return false;
        }

        QByteArray block;
        QDataStream out(&block, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_4_0);
        out << r;
        out.device()->seek(0);

        socket->write(block);
        socket->flush();
        socket->waitForBytesWritten(BITCOIN_IPC_CONNECT_TIMEOUT);
        socket->disconnectFromServer();

        delete socket;
        socket = nullptr;
        fResult = true;
    }

    return fResult;
}

PaymentServer::PaymentServer(QObject* parent, bool startLocalServer)
    : QObject(parent)
{
    // Install global event filter to catch QFileOpenEvents
    // on Mac: sent when you click factor: links
    // other OSes: helpful when dealing with payment request files
    if (parent)
        parent->installEventFilter(this);

    QString name = ipcServerName();

    // Clean up old socket leftover from a crash:
    QLocalServer::removeServer(name);

    if (startLocalServer)
    {
        uriServer = new QLocalServer(this);

        if (!uriServer->listen(name)) {
            // constructor is called early in init, so don't use "Q_EMIT message()" here
            QMessageBox::critical(nullptr, tr("Payment request error"),
                tr("Cannot start factor: click-to-pay handler"));
        }
        else {
            connect(uriServer, &QLocalServer::newConnection, this, &PaymentServer::handleURIConnection);
        }
    }
}

PaymentServer::~PaymentServer() = default;

//
// OSX-specific way of handling factor: URIs
//
bool PaymentServer::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() == QEvent::FileOpen) {
        QFileOpenEvent *fileEvent = static_cast<QFileOpenEvent*>(event);
        if (!fileEvent->file().isEmpty())
            handleURIOrFile(fileEvent->file());
        else if (!fileEvent->url().isEmpty())
            handleURIOrFile(fileEvent->url().toString());

        return true;
    }

    return QObject::eventFilter(object, event);
}

void PaymentServer::uiReady()
{
    saveURIs = false;
    for (const QString& s : savedPaymentRequests)
    {
        handleURIOrFile(s);
    }
    savedPaymentRequests.clear();
}

void PaymentServer::handleURIOrFile(const QString& s)
{
    if (saveURIs)
    {
        savedPaymentRequests.insert(s);
        return;
    }

    if (s.startsWith("bitcoin:", Qt::CaseInsensitive))
    {
        Q_EMIT message(tr("URI handling"), tr("Bitcoin payment URIs are not accepted. Request a factor: URI instead."),
            CClientUIInterface::MSG_ERROR);
    }
    else if (s.startsWith("factor://", Qt::CaseInsensitive))
    {
        Q_EMIT message(tr("URI handling"), tr("'factor://' is not a valid URI. Use 'factor:' instead."),
            CClientUIInterface::MSG_ERROR);
    }
    else if (s.startsWith(FACTOR_URI_PREFIX, Qt::CaseInsensitive))
    {
        QUrlQuery uri((QUrl(s)));
        // normal URI
        {
            SendCoinsRecipient recipient;
            if (GUIUtil::parseBitcoinURI(s, &recipient))
            {
                std::string error_msg;
                const CTxDestination dest = DecodeDestination(recipient.address.toStdString(), error_msg);

                if (!IsValidDestination(dest)) {
                    if (uri.hasQueryItem("r")) {  // payment request
                        Q_EMIT message(tr("URI handling"),
                            tr("Cannot process payment request because BIP70 is not supported.\n"
                               "Due to widespread security flaws in BIP70 it's strongly recommended that any merchant instructions to switch wallets be ignored.\n"
                               "If you are receiving this error, request a factor: payment URI from the merchant."),
                            CClientUIInterface::ICON_WARNING);
                    }
                    Q_EMIT message(tr("URI handling"), QString::fromStdString(error_msg),
                        CClientUIInterface::MSG_ERROR);
                }
                else
                    Q_EMIT receivedPaymentRequest(recipient);
            }
            else
                Q_EMIT message(tr("URI handling"),
                    tr("URI cannot be parsed! This can be caused by an invalid FACTOR address or malformed URI parameters."),
                    CClientUIInterface::ICON_WARNING);

            return;
        }
    }

    if (QFile::exists(s)) // payment request file
    {
        Q_EMIT message(tr("Payment request file handling"),
            tr("Cannot process payment request because BIP70 is not supported.\n"
               "Due to widespread security flaws in BIP70 it's strongly recommended that any merchant instructions to switch wallets be ignored.\n"
               "If you are receiving this error, request a factor: payment URI from the merchant."),
            CClientUIInterface::ICON_WARNING);
    }
}

void PaymentServer::handleURIConnection()
{
    QLocalSocket* clientConnection = uriServer->nextPendingConnection();
    if (!clientConnection) return;

    auto buffer = std::make_shared<QByteArray>();
    auto complete = std::make_shared<bool>(false);
    QTimer* timeout = new QTimer(clientConnection);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, clientConnection, &QLocalSocket::abort);

    const auto readMessage = [this, clientConnection, buffer, complete, timeout] {
        if (*complete) return;
        if (clientConnection->bytesAvailable() > MAX_URI_IPC_BYTES - buffer->size()) {
            *complete = true;
            clientConnection->abort();
            return;
        }
        buffer->append(clientConnection->readAll());
        if (buffer->size() < static_cast<qsizetype>(sizeof(quint32))) return;

        QDataStream lengthStream(buffer.get(), QIODevice::ReadOnly);
        lengthStream.setVersion(QDataStream::Qt_4_0);
        quint32 length;
        lengthStream >> length;
        if (length > MAX_URI_IPC_BYTES - static_cast<qint64>(sizeof(quint32)) || length % sizeof(quint16) != 0) {
            *complete = true;
            clientConnection->abort();
            return;
        }
        if (buffer->size() < static_cast<qsizetype>(sizeof(quint32)) + length) return;

        QDataStream in(buffer.get(), QIODevice::ReadOnly);
        in.setVersion(QDataStream::Qt_4_0);
        QString msg;
        in >> msg;
        if (in.status() != QDataStream::Ok) {
            *complete = true;
            clientConnection->abort();
            return;
        }

        *complete = true;
        timeout->stop();
        clientConnection->disconnectFromServer();
        handleURIOrFile(msg);
    };
    connect(clientConnection, &QLocalSocket::readyRead, this, readMessage);
    connect(clientConnection, &QLocalSocket::disconnected, this, [clientConnection, readMessage] {
        readMessage();
        clientConnection->deleteLater();
    });
    timeout->start(URI_IPC_READ_TIMEOUT);
    readMessage();
    if (clientConnection->state() == QLocalSocket::UnconnectedState) clientConnection->deleteLater();
}

void PaymentServer::setOptionsModel(OptionsModel *_optionsModel)
{
    this->optionsModel = _optionsModel;
}

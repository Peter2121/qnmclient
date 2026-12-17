#include "utils.h"

#include <QLocalServer>
#include <QLocalSocket>
#include <QRegularExpression>
#include <QtDebug>

#include <sys/types.h>
#include <sys/sysctl.h>
#include <unistd.h>

bool Utils::validateIPv6( QString IP )
{
  bool ok;

  if ( IP.count(":") < 2)
     return false;

  // Validate the V6 blocks
  for ( int i = 0; i <= 7; ++i )
  {
     if ( IP.section(":", i, i).isEmpty() )
       continue;

     // Check if valid hex
     IP.section(":", i,i).toInt(&ok, 16);
     if (!ok)
        return false;
  }

  return true;
}

bool Utils::validateIPv4( QString IP )
{
  int num;
  bool ok;

  if ( IP.indexOf(".") == -1 )
     return false;

  // Make sure this is a number after the . is taken out
  QString tmp;
  tmp = IP;
  tmp.replace(".", "");
  tmp.toLong(&ok);
  if (!ok)
     return false;
    
  if ( IP.count(".") != 3)
     return false;

  // Validate the V4 blocks
  for ( int i = 0; i <= 3; ++i )
  {
     if ( IP.section(".", i, i).isEmpty() )
        return false;

     if ( IP.section(".", i, i).size() > 3 )
        return false;

     num = IP.section(".", i,i).toInt(&ok);
     if (!ok)
        return false;

     if ( num > 255 || num < 0)
        return false;
  }
    
  return true;
}

QString Utils::getSysctlString(const QString& name)
{
    const QByteArray n = name.toLocal8Bit();
    size_t len = 0;
    if ( sysctlbyname(n.constData(), nullptr, &len, nullptr, 0) != 0 || len == 0 )
        return QString();
    QByteArray buf(static_cast<int>(len), '\0');
    if ( sysctlbyname(n.constData(), buf.data(), &len, nullptr, 0) != 0 )
        return QString();
    return QString::fromLocal8Bit(buf.constData());    // up to the terminating 0
}

QString Utils::getDeviceDescription(const QString& device)
{
    // "re0" -> driver "re", unit "0"; "mlx5en0" -> "mlx5en", "0"
    static const QRegularExpression rx("^(.*\\D)(\\d+)$");
    const QRegularExpressionMatch m = rx.match(device);
    if ( ! m.hasMatch() )
        return QString();
    return getSysctlString("dev." + m.captured(1) + "." + m.captured(2) + ".%desc");
}

QLocalServer* Utils::claimSingleInstance(const QString& key)
{
    const QString name = key + "-" + QString::number(getuid());
    {
        QLocalSocket probe;
        probe.connectToServer(name);
        if ( probe.waitForConnected(500) )
        {
            // Another instance runs; the connection asks it to show itself
            probe.disconnectFromServer();
            return nullptr;
        }
    }
    QLocalServer::removeServer(name);   // socket left behind by a crashed instance
    QLocalServer* server = new QLocalServer();
    if ( ! server->listen(name) )
        qWarning() << "claimSingleInstance: cannot listen on" << name << ":" << server->errorString();
    // The connections themselves carry no data
    QObject::connect(server, &QLocalServer::newConnection, server, [server]() {
        while ( QLocalSocket* c = server->nextPendingConnection() )
            c->deleteLater();
    });
    return server;
}

QString Utils::getConfFileValue(QString, QString, int)
{
    return QString();
}

QString Utils::getConfFileValue(QString, QString, QString, int)
{
    return QString();
}

bool Utils::setConfFileValue(QString, QString, QString)
{
    return false;
}

bool Utils::setConfFileValue(QString, QString, QString, int)
{
    return false;
}

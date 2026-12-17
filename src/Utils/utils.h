#include <QString>

#ifndef UTILS_H
#define UTILS_H

class QLocalServer;

class Utils
{
public:
   static bool validateIPv6(QString);
   static bool validateIPv4(QString);
   // Read a string sysctl (e.g. "net.wlan.0.%parent", "dev.re.0.%desc").
   // Read-only, no root needed. Empty if it doesn't exist.
   static QString getSysctlString(const QString& name);
   // Hardware description of a device, e.g. "re0" -> sysctl "dev.re.0.%desc".
   // Empty if unknown.
   static QString getDeviceDescription(const QString& device);
   // One instance of a program per user. Returns nullptr if an instance with
   // this key already runs - that instance is asked to show itself (its
   // server's newConnection() signal fires) and the caller should exit.
   // Otherwise returns a listening server owned by the caller: connect its
   // newConnection() signal to show/raise the window.
   static QLocalServer* claimSingleInstance(const QString& key);

   // Placeholders for the configuration-file helpers of the original TrueOS
   // tool, used only by qnmclient's hidden features H1-H3 (QNMCLIENT_PORT.md, section 8).
   // They do nothing: getConfFileValue() returns an empty string,
   // setConfFileValue() returns false. Those features must be rewritten for
   // nmdaemon before they are turned on again.
   static QString getConfFileValue(QString file, QString key, int occur);
   static QString getConfFileValue(QString file, QString key, QString valueRx, int occur);
   static bool setConfFileValue(QString file, QString oldKey, QString newKey);
   static bool setConfFileValue(QString file, QString oldKey, QString newKey, int occur);
};

#endif // UTILS_H

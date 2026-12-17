#ifndef NETMAN_H
#define NETMAN_H

#define IFCONFIG QString("/sbin/ifconfig")

#include <memory>
#include <qdialog.h>
#include <QJsonObject>
#include <QListWidgetItem>
#include <QProcess>
#include <QVector>
#include "ui_networkman.h"
#include "../NMDaemonClient/nmdaemoncheckstatus.h"

class NetworkMan : public QDialog, private Ui::NetworkMan
{
        Q_OBJECT

public:
        NetworkMan() : QDialog()
        {
          setupUi(this);
        }

public slots:
    void Init();
    void slotSingleInstance();

private slots:
    void detectDev();
    void DevSelectionChanged();
    void PropertiesSlot();
    void slotListRightClick( const QPoint &pos );
    void slotDisableDevice();
    void slotEnableDevice();
    void slotShowInfoConfig();
    void slotDoubleClick( QListWidgetItem * item );
    void loadGlobals();
    void slotSave();
    void slotClose();
    void slotCheckGlobalText();
    void slotPublicDNS1Clicked();
    void slotPublicDNS2Clicked();
    void slotIPV6DNS1Clicked();
    void slotIPV6DNS2Clicked();
    void slotShowError(QString source, QString message);


private:
    // Features nmdaemon doesn't support yet (QNMCLIENT_PORT.md, section
    // "Hidden features"). While a flag is false, the feature's widgets are
    // hidden and its settings are neither loaded nor saved. Set it to true
    // once nmdaemon supports the feature and its code here uses nmdaemon.
    static constexpr bool FEATURE_HOSTNAME = false;        // H1: hostname and domain name
    static constexpr bool FEATURE_IPV6 = false;            // H2: IPv6 gateway, IPv6 DNS, ipv6_activate_all_interfaces
    static constexpr bool FEATURE_DHCP_OVERRIDES = false;  // H3: custom DNS / no gateway kept over DHCP renewals
    static constexpr bool FEATURE_NEW_WLAN = false;        // H4: create wlanN for a new wireless device
    static constexpr bool FEATURE_CUSTOM_GATEWAY = false;  // H7: default gateway kept in rc.conf (defaultrouter)

    // One network interface, from nmdaemon's IF_LIST
    struct NetDev
    {
        QString name;       // "INTERFACE NAME", e.g. "re0", "wlan0"
        QString hwName;     // hardware description (sysctl), for a wlan that of its parent card
        bool wireless = false;
        bool up = false;    // administratively up ("UP")
        QString status;     // link state ("STATUS"): ACTIVE, ASSOCIATED, NO_CARRIER, ...
        QString ipv4;       // primary IPv4 address
        QString netmask4;
        QString ipv6;       // first IPv6 address (primary first)
        QString mac;        // aa:bb:cc:dd:ee:ff
    };
    static NetDev parseDevice(const QJsonObject& jif);
    static bool isListedDevice(const QString& name);
    static QString statusText(const QString& status);

    std::unique_ptr<NMDaemonCheckStatus> nmd;
    // What loadGlobals() read, so slotSave() writes only what changed and
    // keeps what isn't shown
    QString loadedDNS1, loadedDNS2, loadedSearch, loadedGateway;
    QString resolvDomain;           // resolv.conf's "domain"
    QStringList resolvOtherServers; // name servers not shown (IPv6, 3rd+ IPv4)
    static QString ipText(const QLineEdit* line);   // "" for an empty masked field
    QVector<NetDev> devices;
    int workingDev;
    QMenu *popup;
    // Fill the list widget from devices; select the device named select
    // (the first one if it isn't listed)
    void fillDeviceList(const QString& select = QString());
    void startDeviceTool(const NetDev& dev, const QStringList& arguments);
    bool checkWifiWlans( QString Key );
    QString getNextAvailWlan();

signals:
	void changed(bool);

} ;
#endif // NETPROPERTIES_H

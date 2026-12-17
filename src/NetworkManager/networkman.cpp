/****************************************************************************
** ui.h extension file, included from the uic-generated form implementation.
**
** If you want to add, delete, or rename functions or slots, use
** Qt Designer to update this file, preserving your code.
**
** You should not define a constructor or destructor in this file.
** Instead, write your code in functions called init() and destroy().
** These will automatically be called by the form's constructor and
** destructor.
*****************************************************************************/
#include <iostream>
#include <QDir>
#include <QFile>
#include <QtNetwork/QHostAddress>
#include <QMenu>
#include <QString>
#include <QTemporaryFile>
#include <QTextStream>
#include <QJsonArray>
#include <QMessageBox>
#include <QTimer>
#include <unistd.h>
#include <sys/types.h>

#include "networkman.h"
#include "ui_networkman.h"
#include "dnslist.h"
#include "../Utils/utils.h"

// Set our max number of wlan[0-9] devices we'll support
#define MAX_WLAN_DEVICES 10

#define PREFIX QString("/usr/local")

using namespace std;

void NetworkMan::Init()
{
    workingDev = -1;
    popup = nullptr;

    // Everything shown is read, and everything saved is written, through
    // nmdaemon (QNMCLIENT_PORT.md, phases 1 and 2)
    nmd = std::make_unique<NMDaemonCheckStatus>();
    connect(nmd.get(), &NMDaemonClient::dataError, this, &NetworkMan::slotShowError);

    // Set global slots
    connect(pushSave, SIGNAL(clicked()), this, SLOT(slotSave()) );
    connect(pushClose, SIGNAL(clicked()), this, SLOT(slotClose()) );

    // Set slots for the network devices tab
    connect(listNetDev, SIGNAL(itemSelectionChanged()), this, SLOT(DevSelectionChanged()) );
    connect(pushConfigure, SIGNAL(clicked()), this, SLOT(PropertiesSlot()) );
    listNetDev->setContextMenuPolicy( Qt::CustomContextMenu );
    connect(listNetDev, SIGNAL(itemDoubleClicked( QListWidgetItem *) ), this, SLOT(slotDoubleClick(QListWidgetItem *) ) );
    connect(listNetDev, SIGNAL(customContextMenuRequested( const QPoint &) ), this, SLOT(slotListRightClick(const QPoint &) ) );

    // Set the slots for the advanced tab
    connect(lineDNS1, SIGNAL(textChanged(const QString &)), this, SLOT(slotCheckGlobalText()) );
    connect(lineDNS2, SIGNAL(textChanged(const QString &)), this, SLOT(slotCheckGlobalText()) );
    connect(lineIPv6DNS1, SIGNAL(textChanged(const QString &)), this, SLOT(slotCheckGlobalText()) );
    connect(lineIPv6DNS2, SIGNAL(textChanged(const QString &)), this, SLOT(slotCheckGlobalText()) );
    connect(lineGateway, SIGNAL(textChanged(const QString &)), this, SLOT(slotCheckGlobalText()) );
    connect(lineIPv6Gateway, SIGNAL(textChanged(const QString &)), this, SLOT(slotCheckGlobalText()) );
    connect(lineHostname, SIGNAL(textChanged(const QString &)), this, SLOT(slotCheckGlobalText()) );
    connect(lineDomainName, SIGNAL(textChanged(const QString &)), this, SLOT(slotCheckGlobalText()) );
    connect(lineSearchDomain, SIGNAL(textChanged(const QString &)), this, SLOT(slotCheckGlobalText()) );

    connect(groupDNS, SIGNAL(clicked(bool)), this, SLOT(slotCheckGlobalText()) );
    connect(groupGateway, SIGNAL(clicked(bool)), this, SLOT(slotCheckGlobalText()) );
    connect(groupIPv6, SIGNAL(clicked(bool)), this, SLOT(slotCheckGlobalText()) );

    connect(PublicDNS1, SIGNAL(clicked()), this, SLOT(slotPublicDNS1Clicked()) );
    connect(PublicDNS2, SIGNAL(clicked()), this, SLOT(slotPublicDNS2Clicked()) );
    connect(IPV6DNS1Button, SIGNAL(clicked()), this, SLOT(slotIPV6DNS1Clicked()) );
    connect(IPV6DNS2Button, SIGNAL(clicked()), this, SLOT(slotIPV6DNS2Clicked()) );

    // Hide the features nmdaemon doesn't support yet (FEATURE_* in networkman.h)
    textLabel11->setVisible(FEATURE_HOSTNAME);
    lineHostname->setVisible(FEATURE_HOSTNAME);
    label_8->setVisible(FEATURE_HOSTNAME);
    lineDomainName->setVisible(FEATURE_HOSTNAME);
    groupBoxMisc->setVisible(FEATURE_HOSTNAME);
    groupIPv6->setVisible(FEATURE_IPV6);
    if ( ! FEATURE_IPV6 )
        groupIPv6->setChecked(false);
    groupGateway->setVisible(FEATURE_CUSTOM_GATEWAY);

    // Load any global settings
    loadGlobals();
    // Filling the fields fires their change signals: nothing to apply yet
    pushSave->setEnabled(false);

    // Start the device detection process
    detectDev();
}

// Interfaces not shown in the device list (prefix or part of the name),
// as in the original tool
bool NetworkMan::isListedDevice(const QString& name)
{
    if ( name.startsWith("lo") )
        return false;
    static const QStringList hidden = { "fwe", "ipfw", "lagg", "plip", "pfsync", "pflog", "usbus", "vboxnet", "tun" };
    for ( const QString& h : hidden )
        if ( name.contains(h) )
            return false;
    return true;
}

// One IF_LIST entry -> NetDev. Addresses are objects like
// { "ADDRESS TYPE": "BCAST", "BCAST": { "IPV4 ADDRESS": ..., ... }, "PRIMARY": true };
// the MAC comes as "LINK ADDRESS": "<ifname>:aa.bb.cc.dd.ee.ff".
NetworkMan::NetDev NetworkMan::parseDevice(const QJsonObject& jif)
{
    NetDev d;
    d.name = jif.value(QString::fromStdString(JSON_PARAM_IF_NAME)).toString();
    d.up = jif.value(QString::fromStdString(JSON_PARAM_UP)).toBool();
    d.status = jif.value(QString::fromStdString(JSON_PARAM_STATUS)).toString();
    d.wireless = jif.value(QString::fromStdString(JSON_PARAM_MEDIA)).toString().startsWith("IEEE 802.11");

    QString ipv6_other;
    bool ipv4_primary = false;
    const QJsonArray addresses = jif.value(QString::fromStdString(JSON_PARAM_ADDRESSES)).toArray();
    for ( const QJsonValue& v : addresses )
    {
        const QJsonObject jaddr = v.toObject();
        const QString type = jaddr.value(QString::fromStdString(JSON_PARAM_ADDR_TYPE)).toString();
        const QJsonObject a = jaddr.value(type).toObject();
        const bool primary = jaddr.value(QString::fromStdString(JSON_PARAM_ADDR_PRIMARY)).toBool();

        const QString link = a.value(QString::fromStdString(JSON_PARAM_LINK_ADDR)).toString();
        if ( d.mac.isEmpty() && link.contains(':') )
        {
            const QString mac = link.section(':', 1).replace('.', ':');
            if ( mac.count(':') == 5 )
                d.mac = mac;
        }
        // IPv4: the first primary address, else the first one
        const QString ip4 = a.value(QString::fromStdString(JSON_PARAM_IPV4_ADDR)).toString();
        if ( ! ip4.isEmpty() && ! ipv4_primary && ( d.ipv4.isEmpty() || primary ) )
        {
            d.ipv4 = ip4;
            d.netmask4 = a.value(QString::fromStdString(JSON_PARAM_IPV4_MASK)).toString();
            ipv4_primary = primary;
        }
        const QString ip6 = a.value(QString::fromStdString(JSON_PARAM_IPV6_ADDR)).toString();
        if ( ! ip6.isEmpty() )
        {
            if ( primary && d.ipv6.isEmpty() )
                d.ipv6 = ip6;
            else if ( ipv6_other.isEmpty() )
                ipv6_other = ip6;
        }
    }
    if ( d.ipv6.isEmpty() )
        d.ipv6 = ipv6_other;

    // Hardware name; for wlanN that of its parent card (net.wlan.N.%parent)
    QString hw_device = jif.value(QString::fromStdString(JSON_PARAM_DRIVER_NAME)).toString();
    if ( hw_device.isEmpty() )
        hw_device = d.name;
    if ( d.wireless && hw_device.startsWith("wlan") )
    {
        const QString parent = Utils::getSysctlString("net.wlan." + hw_device.mid(4) + ".%parent");
        if ( ! parent.isEmpty() )
            hw_device = parent;
    }
    d.hwName = Utils::getDeviceDescription(hw_device);
    if ( d.hwName.isEmpty() && d.wireless )
        d.hwName = tr("Unknown Wireless Device");
    return d;
}

QString NetworkMan::statusText(const QString& status)
{
    if ( status == "ACTIVE" )      return tr("active");
    if ( status == "ASSOCIATED" )  return tr("associated");
    if ( status == "RUNNING" )     return tr("running");
    if ( status == "NO_CARRIER" )  return tr("no carrier");
    return tr("unknown");
}

void NetworkMan::detectDev()
{
    // Keep the selected device selected across the refresh
    const int prev = listNetDev->currentRow();
    const QString selected = ( prev >= 0 && prev < devices.size() ) ? devices[prev].name : QString();

    listNetDev->clear();
    textGlobalError->setText(tr("Detecting Devices...") );
    pushConfigure->setEnabled(false);

    devices.clear();
    if ( ! nmd->UpdateStatusInterfaces() )
    {
        textGlobalError->setText(tr("Cannot get the network interfaces from nmdaemon"));
        return;
    }

    const QJsonArray interfaces = nmd->getLastIfStatus();
    for ( const QJsonValue& v : interfaces )
    {
        NetDev d = parseDevice(v.toObject());
        if ( d.name.isEmpty() || ! isListedDevice(d.name) )
            continue;

        if ( d.wireless && ! d.name.startsWith("wlan") )
        {
            // A wireless card without its wlan device.
            // H4: hidden until nmdaemon can create wlan devices. Note: IF_LIST
            // only lists ifnet interfaces, so a card without a wlan device
            // never shows up here - re-enabling H4 needs another way to find
            // such cards (sysctl net.wlan.devices).
            if ( FEATURE_NEW_WLAN && ! checkWifiWlans("wlans_" + d.name) )
            {
                QMessageBox msgBox;
                msgBox.setText(tr("A new wireless device (%1) has been detected.").arg(d.name));
                msgBox.setInformativeText(tr("Do you want to enable this device now?"));
                auto enableButton = msgBox.addButton(tr("Enable"), QMessageBox::AcceptRole);
                msgBox.addButton(QMessageBox::Cancel);
                msgBox.exec();
                if ( msgBox.clickedButton() == enableButton )
                {
                    // Get the next available wlan[0-9] device
                    const QString wlan = getNextAvailWlan();

                    QTemporaryFile tmpfile;
                    if ( tmpfile.open() ) {
                        QTextStream streamout( &tmpfile );
                        streamout << "#!/bin/sh\n";
                        streamout << IFCONFIG + wlan + " create wlandev " + d.name + "\n";
                        streamout << "echo 'wlans_" + d.name + "=\"" + wlan + "\"' >>/etc/rc.conf\n";
                        tmpfile.close();
                    }

                    // Create our script to setup the child wlan device
                    system("sh " + tmpfile.fileName().toLatin1());

                    // re-start the device detection process
                    QTimer::singleShot(100,  this,  SLOT(detectDev()));
                }
            }
            continue;
        }
        devices.push_back(d);
    }

    textGlobalError->setText("");
    fillDeviceList(selected);
}

void NetworkMan::fillDeviceList(const QString& select)
{
    listNetDev->clear();
    for ( const NetDev& d : devices )
    {
        QPixmap PixmapIcon( PREFIX + "/share/trueos/qnmclient/pics/" + (d.wireless ? "network_wifi.png" : "network_local.png") );
        listNetDev->addItem(new QListWidgetItem(PixmapIcon.scaled(32,32), d.name + " (" + d.hwName + ")") );
    }
    pushConfigure->setEnabled( ! devices.isEmpty() );
    int row = 0;
    for ( int i = 0; i < devices.size(); i++ )
        if ( devices[i].name == select )
            row = i;
    if ( ! devices.isEmpty() )
        listNetDev->setCurrentRow(row);
    DevSelectionChanged();
}

QString NetworkMan::getNextAvailWlan()
{
   QString tmp;
   QString line;
   bool avail;

   QFile file( "/etc/rc.conf" );
   if ( file.open( QIODevice::ReadOnly ) ) {
     QTextStream stream( &file );

     for ( int i = 0; i< MAX_WLAN_DEVICES; i++)
     {
        // Jump back to beginning of file
        stream.seek(0);
        avail = true;

        while ( !stream.atEnd() ) {
          line = stream.readLine(); // line of text excluding '\n'

          // If the KEY is found in the line, continue processing
          if ( line.indexOf("wlans_", 0) != -1 && line.indexOf("=") != -1 )
          {
             // Found a wlan_ line, check the wlan device to see if its available
             if ( line.indexOf("wlan" + tmp.setNum(i) ) != -1)
               avail = false;
          }
        }

        if (avail) {
          line = "wlan" + tmp.setNum(i);
          return line;
        }
      }


     file.close();
   }

   tmp = "";
   return tmp;

}

void NetworkMan::DevSelectionChanged()
{
   const int sel = listNetDev->currentRow();
   if ( sel < 0 || sel >= devices.size() )
      return;

   pushConfigure->setEnabled(true);
   const NetDev& d = devices[sel];

   textStatusLabel1->setText(tr("IPv4 Address:"));
   textStatus1->setText( d.ipv4 + "    " + tr("Netmask: ") + d.netmask4);

   textStatusLabel2->setText(tr("IPv6 Address:"));
   textStatus2->setText( d.ipv6 );

   if ( d.wireless ) {
     textStatusLabel4->setText(tr("SSID:"));
     const QJsonObject wifi = nmd->GetWifiStatus(d.name);
     textStatus4->setText( wifi.value(QString::fromStdString(JSON_PARAM_SSID)).toString() );
   } else {
     textStatusLabel4->setText(tr("MAC Address:"));
     textStatus4->setText( d.mac );
   }

   textStatusLabel3->setText(tr("Status:"));
   textStatus3->setText( statusText(d.status) );
}

bool NetworkMan::checkWifiWlans( QString Key )
{
QFile file( "/etc/rc.conf" );
    if ( file.open( QIODevice::ReadOnly ) ) {
        QTextStream stream( &file );
        QString line;
        while ( !stream.atEnd() ) {
            line = stream.readLine(); // line of text excluding '\n'

          // If the KEY is found in the line, continue processing
          if ( line.indexOf(Key, 0) != -1)
          {
            return true;
          }
        }
        file.close();
    }

    return false;
}

void NetworkMan::PropertiesSlot()
{
    workingDev = listNetDev->currentRow();
    if ( workingDev < 0 || workingDev >= devices.size() )
        return;
    startDeviceTool(devices[workingDev], QStringList() << devices[workingDev].name);
}

// qnmcliwifi / qnmclieth for a device. They talk to nmdaemon themselves, so
// they run as the user too (no pc-su / sudo).
void NetworkMan::startDeviceTool(const NetDev& dev, const QStringList& arguments)
{
    const QString tool = dev.wireless ? "qnmcliwifi" : "qnmclieth";
    if ( ! QProcess::startDetached(tool, arguments) )
        QMessageBox::warning(this, tr("Cannot start %1").arg(tool), tr("%1 could not be started.").arg(tool));
}


void NetworkMan::loadGlobals()
{
    QString tmp;
    if ( FEATURE_HOSTNAME ) {
        lineHostname->setText(Utils::getConfFileValue("/etc/rc.conf", "hostname=", 1).section(".",0,0));
        lineDomainName->setText(Utils::getConfFileValue("/etc/rc.conf", "hostname=",1).section(".",1,100));
    }

    // Default gateway (H7: hidden until nmdaemon can read and write rc.conf's
    // defaultrouter on its own). RCCONF_READ reports it only as "IPV4 GATEWAY"
    // of a static address in the same subnet; otherwise show the current
    // default route (RT_DEF_GET), unchecked, as before.
    if ( FEATURE_CUSTOM_GATEWAY ) {
    QString rc_gateway;
    const QJsonObject rcconf = nmd->GetRcConf();
    const QJsonArray rc_interfaces = rcconf.value(QString::fromStdString(JSON_PARAM_INTERFACES)).toArray();
    for ( const QJsonValue& vif : rc_interfaces )
    {
        const QJsonArray addresses = vif.toObject().value(QString::fromStdString(JSON_PARAM_ADDRESSES)).toArray();
        for ( const QJsonValue& va : addresses )
        {
            const QString gw = va.toObject().value(QString::fromStdString(JSON_PARAM_IPV4_GW)).toString();
            if ( ! gw.isEmpty() && rc_gateway.isEmpty() )
                rc_gateway = gw;
        }
    }
    if ( rc_gateway.isEmpty() )
    {
       groupGateway->setChecked(false);
       lineGateway->setText( nmd->GetRouteDefault4().second );
    } else {
       groupGateway->setChecked(true);
       lineGateway->setText( rc_gateway );
    }
    loadedGateway = ipText(lineGateway);
    }

    // DNS (RESOLVCONF_READ): the first two IPv4 name servers, the search domains
    const QJsonObject resolv = nmd->GetResolvConf();
    QStringList dns4;
    resolvOtherServers.clear();
    const QJsonArray nameservers = resolv.value(QString::fromStdString(JSON_PARAM_NAMESERVERS)).toArray();
    for ( const QJsonValue& v : nameservers )
    {
        if ( Utils::validateIPv4(v.toString()) && dns4.size() < 2 )
            dns4 << v.toString();
        else
            resolvOtherServers << v.toString();
    }
    lineDNS1->setText( dns4.value(0) );
    lineDNS2->setText( dns4.value(1) );
    QStringList search;
    const QJsonArray search_domains = resolv.value(QString::fromStdString(JSON_PARAM_SEARCH_DOMAINS)).toArray();
    for ( const QJsonValue& v : search_domains )
        search << v.toString();
    lineSearchDomain->setText( search.join(" ") );
    resolvDomain = resolv.value(QString::fromStdString(JSON_PARAM_HOST_DOMAIN)).toString();
    loadedDNS1 = ipText(lineDNS1);
    loadedDNS2 = ipText(lineDNS2);
    loadedSearch = lineSearchDomain->text().simplified();

    // Check if we are using custom DNS
    if ( FEATURE_DHCP_OVERRIDES ) {
        // H3: custom DNS = an override in the DHCP client configuration
        if( 0 == system("service dhclient status") ){
          tmp = Utils::getConfFileValue("/etc/dhclient.conf", "supersede domain-name-servers", 1);
        }else if( 0 == system("service dhcpcd status")){
          tmp = Utils::getConfFileValue("/usr/local/etc/dhcpcd.conf", "static domain_name_servers", 1);
        }
        groupDNS->setChecked( ! tmp.isEmpty() );
    } else {
        // Without H3 the DNS servers are only those of resolv.conf: keep the
        // group editable whenever resolv.conf has IPv4 servers
        groupDNS->setChecked( ! lineDNS1->text().isEmpty() || ! lineDNS2->text().isEmpty() );
    }

    // Check for IPv6 settings
    if ( FEATURE_IPV6 ) {
        lineIPv6DNS1->setText(Utils::getConfFileValue("/etc/resolv.conf", "nameserver ", "\\b.*:.*:.*\\b", 1) );
        lineIPv6DNS2->setText(Utils::getConfFileValue("/etc/resolv.conf", "nameserver ", "\\b.*:.*:.*\\b", 2) );
        lineIPv6Gateway->setText(Utils::getConfFileValue("/etc/rc.conf", "ipv6_defaultrouter=", 1) );
        tmp = Utils::getConfFileValue("/etc/rc.conf", "ipv6_activate_all_interfaces=", 1) ;
        groupIPv6->setChecked( tmp == "YES" );
    }
}


void NetworkMan::slotDoubleClick( QListWidgetItem *item __unused )
{
    // Start the configuration dialog
    PropertiesSlot();
}


void NetworkMan::slotListRightClick( const QPoint &pos __unused )
{
    const int currentItem = listNetDev->currentRow();
    if ( currentItem < 0 || currentItem >= devices.size() )
        return;

    popup = new QMenu();
    popup->addAction( tr("Configure ") + devices[currentItem].name, this, SLOT(PropertiesSlot()));
    popup->addAction( tr("Device Information"), this, SLOT(slotShowInfoConfig()));
    // Done by nmdaemon (IF_ENABLE / IF_DISABLE) - no root needed here
    popup->addSeparator();
    if ( ! devices[currentItem].up ) {
      popup->addAction( tr("Enable device"), this, SLOT(slotEnableDevice()));
    } else {
      popup->addAction( tr("Disable device"), this, SLOT(slotDisableDevice()));
    }
    popup->exec( QCursor::pos() );
}


void NetworkMan::slotDisableDevice()
{
    const int currentItem = listNetDev->currentRow();
    if ( currentItem < 0 || currentItem >= devices.size() )
        return;
    // A failure is reported through dataError (slotShowError)
    nmd->DisableInterface(devices[currentItem].name);
    detectDev();
}

void NetworkMan::slotEnableDevice()
{
    const int currentItem = listNetDev->currentRow();
    if ( currentItem < 0 || currentItem >= devices.size() )
        return;
    nmd->EnableInterface(devices[currentItem].name);
    detectDev();
}


void NetworkMan::slotShowInfoConfig()
{
    workingDev = listNetDev->currentRow();
    if ( workingDev < 0 || workingDev >= devices.size() )
        return;
    startDeviceTool(devices[workingDev], QStringList() << "info" << devices[workingDev].name);
}

void NetworkMan::slotCheckGlobalText()
{

   pushSave->setEnabled(false);
   QRegExp hostnameRegExp("^(([a-z0-9][a-z0-9-].*[a-z0-9])|([a-z0-9]+))$");
   textGlobalError->setText("");

    if ( FEATURE_IPV6 && groupIPv6->isChecked() ) {
	QHostAddress addr;
        if ( ! lineIPv6DNS1->text().isEmpty() ) {
            if ( addr.setAddress(lineIPv6DNS1->text()) == false || addr.protocol() != QAbstractSocket::IPv6Protocol ) {
         	textGlobalError->setText(tr("Invalid IPv6 DNS specified"));
	        return;
            }
        }
        if ( ! lineIPv6DNS2->text().isEmpty() ) {
            if ( addr.setAddress(lineIPv6DNS2->text()) == false || addr.protocol() != QAbstractSocket::IPv6Protocol ) {
         	textGlobalError->setText(tr("Invalid IPv6 DNS specified"));
	        return;
            }
        }
        if ( ! lineIPv6Gateway->text().isEmpty() ) {
            if ( addr.setAddress(lineIPv6Gateway->text()) == false || addr.protocol() != QAbstractSocket::IPv6Protocol ) {
         	textGlobalError->setText(tr("Invalid IPv6 Gateway specified"));
	        return;
            }
        }
    }
    
     if(groupDNS->isChecked()){
       if( lineDNS1->text() == "..." && lineDNS2->text() == "..." ){ return; }
       if ( lineDNS1->text() != "..."  && ! Utils::validateIPv4(lineDNS1->text() ) ) {
         textGlobalError->setText(tr("Invalid DNS specified"));
	 return;
       }
       if ( lineDNS2->text() != "..."  && ! Utils::validateIPv4(lineDNS2->text() ) ) {
         textGlobalError->setText(tr("Invalid DNS specified"));
	 return;
       }
     }
    
    
     if ( FEATURE_CUSTOM_GATEWAY && groupGateway->isChecked() && ! Utils::validateIPv4(ipText(lineGateway)) ) {
         textGlobalError->setText(tr("Invalid Gateway specified"));
	 return;
     }
     
     /**
     Hostnames must:
     - Contain only a-z, 0-9, and hyphens (-)
     - Not have a hyphen as the first or last character
     **/
     if ( FEATURE_HOSTNAME ) {
       lineHostname->setText(lineHostname->text().toLower());
       if (lineHostname->text().isEmpty())
       {
         textGlobalError->setText(tr("Please enter a hostname"));
         return;
       }
       else if (hostnameRegExp.indexIn(lineHostname->text()) == -1)
       {
          textGlobalError->setText(tr("Hostname may only contain letters and numbers"));
          return;
       }
     }

     pushSave->setEnabled(true);

}

void NetworkMan::slotClose()
{
   close();
}

void NetworkMan::slotSave()
{
   // H1: hostname and domain name
   if ( ! FEATURE_HOSTNAME ) {
       // hidden: nothing loaded, nothing saved
   }
   else if ( !lineDomainName->text().isEmpty() && (lineDomainName->text().toLower() != Utils::getConfFileValue("/etc/rc.conf", "hostname=lineHostname.lineDomainName", "", 1).toLower() ) ) {
            Utils::setConfFileValue("/etc/rc.conf", "hostname=", "hostname=\"" + lineHostname->text() + "." + lineDomainName->text() + "\"", -1);
            Utils::setConfFileValue("/etc/hosts", "::1", "::1\t\t\tlocalhost " + lineHostname->text() + "." + lineDomainName->text() + " " + lineHostname->text(), -1);
            Utils::setConfFileValue("/etc/hosts", "127.0.0.1", "127.0.0.1\t\tlocalhost " + lineHostname->text() + "." + lineDomainName->text() + " " + lineHostname->text(), -1);
            //QMessageBox::information(this,tr("Computer Restart Required"), tr("You must restart your computer to finish changing your hostname, and domain name") );
   }

    else if ( !lineHostname->text().isEmpty() && (lineHostname->text().toLower() != Utils::getConfFileValue("/etc/rc.conf", "hostname=", 1).toLower() ) ) {
       Utils::setConfFileValue("/etc/rc.conf", "hostname=", "hostname=\"" + lineHostname->text() + "\"", -1);
       Utils::setConfFileValue("/etc/hosts", "::1", "::1\t\t\tlocalhost " + lineHostname->text(), -1);
       Utils::setConfFileValue("/etc/hosts", "127.0.0.1", "127.0.0.1\t\tlocalhost " + lineHostname->text(), -1);
       QMessageBox::information(this,tr("Computer Restart Required"), tr("You must restart your computer to finish changing your hostname") );
    }

   // H7: default gateway. Hidden: RCCONF_WRITE can only set rc.conf's
   // defaultrouter from a static primary address, and removes it for a DHCP
   // one (QNMCLIENT_PORT.md, section 4). When it comes back, only the run-time
   // route is set here (RT_DEF_SET); the boot value needs that nmdaemon change.
   if ( FEATURE_CUSTOM_GATEWAY && groupGateway->isChecked() && ipText(lineGateway) != loadedGateway )
       nmd->SetDefaultGateway4(ipText(lineGateway));

   // DNS: one RESOLVCONF_WRITE, only if something shown changed. It rewrites
   // the whole resolv.conf, so the domain and the name servers not shown
   // (IPv6, a third IPv4 server) are written back as they were read.
   // Unchecked "Enable Custom DNS": resolv.conf is left to the DHCP client
   // (the original tool blanked the name server lines instead).
   if ( groupDNS->isChecked() &&
        ( ipText(lineDNS1) != loadedDNS1 || ipText(lineDNS2) != loadedDNS2 ||
          lineSearchDomain->text().simplified() != loadedSearch ) )
   {
       QJsonArray nameservers;
       if ( ! ipText(lineDNS1).isEmpty() )
           nameservers.append(ipText(lineDNS1));
       if ( ! ipText(lineDNS2).isEmpty() )
           nameservers.append(ipText(lineDNS2));
       for ( const QString& ns : resolvOtherServers )
           nameservers.append(ns);
       QJsonArray search;
       const QStringList domains = lineSearchDomain->text().simplified().split(' ', Qt::SkipEmptyParts);
       for ( const QString& d : domains )
           search.append(d);
       QJsonObject data;
       data.insert(QString::fromStdString(JSON_PARAM_HOST_DOMAIN), resolvDomain);
       data.insert(QString::fromStdString(JSON_PARAM_NAMESERVERS), nameservers);
       data.insert(QString::fromStdString(JSON_PARAM_SEARCH_DOMAINS), search);
       // A failure is reported through dataError (slotShowError). nmdaemon
       // refuses an empty domain (QNMCLIENT_PORT.md, section 4).
       nmd->SetResolvConf(data);
   }

   // If we have custom DNS, make sure it survives a dhclient/dhcpcd run
   // (H3: hidden until nmdaemon supports it)
   if ( ! FEATURE_DHCP_OVERRIDES ) {
     // nothing written to dhclient.conf / dhcpcd.conf
   }
   else if ( lineDNS1->text() != "..." && lineDNS2->text() != "..." && groupDNS->isChecked() ){
     Utils::setConfFileValue("/etc/dhclient.conf", "supersede domain-name-servers", "supersede domain-name-servers " + lineDNS1->text() + ", " + lineDNS2->text() +";");  
     Utils::setConfFileValue("/usr/local/etc/dhcpcd.conf", "static domain_name_servers=", "static domain_name_servers=" + lineDNS1->text() + " " + lineDNS2->text());  
   }else if ( lineDNS1->text() != "..." ){
     Utils::setConfFileValue("/etc/dhclient.conf", "supersede domain-name-servers", "supersede domain-name-servers " + lineDNS1->text() +";");  
     Utils::setConfFileValue("/usr/local/etc/dhcpcd.conf", "static domain_name_servers=", "static domain_name_servers="  + lineDNS1->text());  
   }else if ( lineDNS2->text() != "..." ){
     Utils::setConfFileValue("/etc/dhclient.conf", "supersede domain-name-servers", "supersede domain-name-servers " + lineDNS2->text() +";");  
     Utils::setConfFileValue("/usr/local/etc/dhcpcd.conf", "static domain_name_servers=", "static domain_name_servers=" + lineDNS2->text());  
   }else{
     Utils::setConfFileValue("/etc/dhclient.conf", "supersede domain-name-servers", "");  
     Utils::setConfFileValue("/usr/local/etc/dhcpcd.conf", "static domain_name_servers=", "");  
   }

   // Save the IPv6 stuff (H2). While hidden, rc.conf's IPv6 settings are
   // left as they are - the group is unchecked then, and saving it would
   // remove them.
    if ( ! FEATURE_IPV6 ) {
        // nothing saved
    }
    else if ( groupIPv6->isChecked() ) {
	Utils::setConfFileValue("/etc/rc.conf", "ipv6_activate_all_interfaces=", "ipv6_activate_all_interfaces=\"YES\"", -1);
        if ( ! lineIPv6Gateway->text().isEmpty() ) {
	    Utils::setConfFileValue("/etc/rc.conf", "ipv6_defaultrouter=", "ipv6_defaultrouter=\"" + lineIPv6Gateway->text() + "\"", -1);
        } else {
	    Utils::setConfFileValue("/etc/rc.conf", "ipv6_defaultrouter=", "", -1);
        }
    } else {
	Utils::setConfFileValue("/etc/rc.conf", "ipv6_activate_all_interfaces=", "", -1);
	Utils::setConfFileValue("/etc/rc.conf", "ipv6_defaultrouter=", "", -1);
    }

   // Show what nmdaemon reports now
   loadGlobals();
   pushSave->setEnabled(false);
}

QString NetworkMan::ipText(const QLineEdit* line)
{
    // The address fields have the input mask 999.999.999.999: empty = "..."
    const QString text = line->text().trimmed();
    return text == "..." ? QString() : text;
}

void NetworkMan::slotShowError(QString source, QString message)
{
    QMessageBox::critical(this, tr("Error from %1").arg(source), message);
}

void NetworkMan::slotPublicDNS1Clicked()
{
    DNSList* dlg=new DNSList(this, DNSList::eIPV4);
    dlg->exec();
    if(dlg->success){
        lineDNS1->setText(dlg->ipout);
        slotCheckGlobalText();
    }
}

void NetworkMan::slotPublicDNS2Clicked()
{
    DNSList* dlg=new DNSList(this, DNSList::eIPV4);
    dlg->exec();
    if(dlg->success){
        lineDNS2->setText(dlg->ipout);
        slotCheckGlobalText();
    }
}

void NetworkMan::slotIPV6DNS1Clicked()
{
    DNSList* dlg=new DNSList (this,DNSList::eIPV6);
    dlg->exec();
    if(dlg->success){
        lineIPv6DNS1->setText(dlg->ipout);
        slotCheckGlobalText();
    }
}

void NetworkMan::slotIPV6DNS2Clicked()
{
    DNSList* dlg=new DNSList (this,DNSList::eIPV6);
    dlg->exec();
    if(dlg->success){
        lineIPv6DNS2->setText(dlg->ipout);
        slotCheckGlobalText();
    }
}

void NetworkMan::slotSingleInstance()
{
  this->show();
  this->raise();
}

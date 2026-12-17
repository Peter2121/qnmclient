#ifndef WIFICONFIGWIDGETBASE_H
#define WIFICONFIGWIDGETBASE_H

#include <qfile.h>
#include <qmessagebox.h>
#include <qdialog.h>
#include <qwidget.h>
#include "ui_wificonfigwidgetbase.h"
#include <QProcess>
#include "../NMDaemonClient/nmdaemoncheckstatus.h"
#include "wpasuppnetwork.h"
#include "wifiedit.h"
#include "qlistwidgetitemnet.h"
#include "qlistwidgetitemsec.h"





Q_DECLARE_METATYPE(QSharedPointer<QVector<QJsonObject>>)

class wificonfigwidgetbase : public QWidget, private Ui::wificonfigwidgetbase
{
        Q_OBJECT

public:
        wificonfigwidgetbase();
        ~wificonfigwidgetbase();

    void setDevice( QString Device );
    void showInfo();
    void setIsMain(bool);
    // Are we just editing WPA supplicant? 
    void setModeWPAOnly();
    void autoConnectSSID(QString ssid);

public slots:
    void slotProfileSaved();

private slots:
    void slotClose();
    void slotApply();
    void slotAddHiddenProfile();
    void slotAddNewProfile();
    void slotEditProfile();
    void slotRemoveProfile();
    void slotEnableProfile();
    void slotDisableProfile();
    void slotRemoveProfileSSID(QString RemoveSSID);
    void slotAddNewProfileSSID(QString,QString,bool,QString);
    void slotOK();
    void slotMACClicked();
    void slotCheckGlobalText();
    void SlotStartRefreshSSIDList();
    void slotMoveUp();
    void slotMoveDown();
    void slotFinishRescan();
    void slotItemDoubleClicked(QListWidgetItem*);
    void slotStartRescan();
    void SlotContinueApply(QString,int);
    void SlotFinishRefreshSSIDList(QSharedPointer<QVector<QJsonObject>>);
    void SlotConnect();
    void SlotConnectSuccess(int);
    void SlotConnectError(int, QString);
    void slotShowError(QString, QString);

private:
    int getWpaNetworks(QVector<std::shared_ptr<WpaSuppNetwork>>& nets);
    QString DeviceName;
    bool IsMain;
    NMDaemonCheckStatus* nmd_status;
    QVector<QJsonObject> WPAConfiguredNetworks;
    QVector<std::shared_ptr<WpaSuppNetwork>> WPANetworksSystem;
    QVector<std::shared_ptr<WpaSuppNetwork>> WPANetworksDialog;
    void refreshNetworksList();
    void EditProfile(int);
    QString GetNetSecurity(QString, QString);



signals:
  void connectSSID(QString); //internal signal for launching the connection dialog for an SSID
  void ApplyConfig();
  void RefreshWPANetworks();
  void StartRescan();
} ;
#endif // WIFICONFIGWIDGETBASE_H

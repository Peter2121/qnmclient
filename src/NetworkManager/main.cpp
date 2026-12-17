#include <QApplication>
#include <qlocale.h>
#include <QLocalServer>
#include <QDebug>
#include <QFile>
#include <QObject>
#include <QString>
#include <QTextCodec>
#include <QTranslator>
#include "networkman.h"
#include "../Utils/utils.h"
#define PREFIX QString("/usr/local")

int main( int argc, char ** argv )
{
    QApplication a(argc, argv);
    // One instance per user: a second start brings the running window up
    QLocalServer* instance_server = Utils::claimSingleInstance("qnmclient");
    if ( instance_server == nullptr )
        return 0;
    instance_server->setParent(&a);

    QTranslator translator;
    QLocale mylocale;
    QString langCode = mylocale.name();
    if ( ! QFile::exists(PREFIX + "/share/trueos/i18n/NetworkManager_" + langCode + ".qm" ) )
      langCode.truncate(langCode.indexOf("_"));
    translator.load( QString("NetworkManager_") + langCode, PREFIX + "/share/trueos/i18n/" );
    a.installTranslator( &translator );
    qDebug() << "Locale:" << langCode;
    QTextCodec::setCodecForLocale( QTextCodec::codecForName("UTF-8") ); //Force Utf-8 compliance
    NetworkMan w;

    w.Init();
    w.show();

    a.connect( instance_server, SIGNAL( newConnection() ), &w, SLOT( slotSingleInstance() ) );
    a.connect( &a, SIGNAL( lastWindowClosed() ), &a, SLOT( quit() ) );
    return a.exec();
}

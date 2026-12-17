#include "qlistwidgetitemnet.h"

QListWidgetItemNet::QListWidgetItemNet(const QIcon &icon, const QString &text, QListWidget *parent, int type) :
    QListWidgetItem(icon, text, parent, type)
{
    NetId = -1;
}

int QListWidgetItemNet::GetNetId()
{
    return NetId;
}
void QListWidgetItemNet::SetNetId(int netid)
{
    NetId = netid;
}

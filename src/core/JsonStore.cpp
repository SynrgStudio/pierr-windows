#include "JsonStore.h"

#include <QList>

namespace {
QList<StoreBase *> &stores()
{
    static QList<StoreBase *> list;
    return list;
}
}

StoreBase::StoreBase(QObject *parent) : QObject(parent) { stores().append(this); }

StoreBase::~StoreBase() { stores().removeOne(this); }

void StoreBase::writeAll()
{
    for (StoreBase *store : stores()) store->writeNow();
}

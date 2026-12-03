#include "Registry.h"

#include "Json.h"
#include "Models.h"
#include "Settings.h"

void Registry::registerTypes()
{
    Json::registerGadget<AddonResource>();
    Json::registerGadget<AddonEntry>();
    Json::registerGadget<MediaItem>();
    Json::registerGadget<CastMember>();
    Json::registerGadget<SeasonInfo>();
    Json::registerGadget<Episode>();
    Json::registerGadget<WatchProvider>();
    Json::registerGadget<Saga>();
    for (const auto &extra : extras()) extra();
}

QList<std::function<void()>> &Registry::extras()
{
    static QList<std::function<void()>> list;
    return list;
}

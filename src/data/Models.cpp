#include "Models.h"

#include "Json.h"

QVariant Details::providersQml() const
{
    if (!providers) return {};
    return Json::toMap(*providers);
}

#pragma once

#include "graphics/map/QzssMapGeometry.h"

class IStorage;

namespace QzssMap
{
void showPopup(std::vector<Location> locations, IStorage *storage);
}

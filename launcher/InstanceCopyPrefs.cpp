//
// Created by marcelohdez on 10/22/22.
//

#include "InstanceCopyPrefs.h"

bool InstanceCopyPrefs::allTrue() const
{
    return copySaves && keepPlaytime && copyGameOptions && copyResourcePacks && copyShaderPacks && copyServers && copyMods &&
           copyScreenshots;
}

// Returns a single RegEx string of the selected folders/files to filter out (ex: ".minecraft/saves|.minecraft/server.dat")
QString InstanceCopyPrefs::getSelectedFiltersAsRegex() const
{
    return getSelectedFiltersAsRegex({});
}
QString InstanceCopyPrefs::getSelectedFiltersAsRegex(const QStringList& additionalFilters) const
{
    QStringList filters;

    if (!copySaves)
        filters << "saves";

    if (!copyGameOptions)
        filters << R"(options\.txt)";

    if (!copyResourcePacks)
        filters << "resourcepacks"
                << "texturepacks";

    if (!copyShaderPacks)
        filters << "shaderpacks";

    if (!copyServers)
        filters << R"(servers\.dat)"
                << R"(servers\.dat_old)"
                << "server-resource-packs";

    if (!copyMods)
        filters << "coremods"
                << "mods"
                << "config";

    if (!copyScreenshots)
        filters << "screenshots";

    for (auto filter : additionalFilters) {
        filters << filter;
    }

    // If we have any filters to add, join them as a single regex string to return:
    if (!filters.isEmpty()) {
        return "^[.]?minecraft/(?:" + filters.join("|") + ")(?:/|$)";
    }

    return {};
}

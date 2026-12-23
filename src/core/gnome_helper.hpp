#pragma once

namespace ls {

// Installs resources/gnome-extension, which lets WindowTracker know where windows are on GNOME Wayland
class GnomeHelper {
public:
    enum class State { NotNeeded, Missing, NeedsRelogin, Running };

    static State state();
    static bool install();         // takes effect at the next login
    static void updateInstalled(); // refreshes the files of an earlier app version
};

} // namespace ls

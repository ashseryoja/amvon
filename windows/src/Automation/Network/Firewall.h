#pragma once
#include <QObject>
#include <memory>

namespace amvon {

/// What Windows does with devices that want to reach this program. On other systems everything stays `Unknown`, and nothing is said about it.
struct FirewallState {
    enum class Rule { Unknown, NotAsked, Allowed, Blocked };
    Rule rule = Rule::Unknown;
    /// The network this computer is on is marked as public, so Windows keeps other devices away more strictly.
    bool isPublic = false;
    /// The firewall lets this program through on the kind of network it is on now.
    bool fits = true;
    bool operator==(const FirewallState &) const = default;
};
namespace firewall {
/// Asks the system. Takes a moment: not on the main thread.
FirewallState state();
/// Opens the page of Windows where programs are allowed through the firewall.
void openSettings();
/// Opens the page of Windows where a network is marked as private.
void openNetworkSettings();
}

} // namespace amvon

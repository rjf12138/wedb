#include "fault_injection.h"

#include <csignal>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

namespace wedb {

namespace {

void kill9_now(void)
{
    ::raise(SIGKILL);
    // raise 不应返回；保留兜底，避免极端平台行为。
    ::_exit(128 + SIGKILL);
}

} // namespace

FaultAction fault_action_for(const char *point)
{
    if (point == nullptr) {
        return FaultAction_None;
    }
    const char *configured_point = std::getenv("WEDB_FAULT_POINT");
    const char *configured_action = std::getenv("WEDB_FAULT_ACTION");
    if (configured_point == nullptr || configured_action == nullptr ||
        std::strcmp(configured_point, point) != 0) {
        return FaultAction_None;
    }
    if (std::strcmp(configured_action, "error") == 0) {
        return FaultAction_Error;
    }
    if (std::strcmp(configured_action, "kill9") == 0) {
        return FaultAction_Kill9;
    }
    return FaultAction_None;
}

bool fault_inject(const char *point)
{
    const FaultAction action = fault_action_for(point);
    if (action == FaultAction_Kill9) {
        kill9_now();
    }
    return action == FaultAction_Error;
}

void fault_kill9(const char *point)
{
    if (fault_action_for(point) == FaultAction_Kill9) {
        kill9_now();
    }
}

} // namespace wedb

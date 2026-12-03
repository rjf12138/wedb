#ifndef __WEDB_FAULT_INJECTION_H__
#define __WEDB_FAULT_INJECTION_H__

namespace wedb {

// 仅供测试/演练使用的故障注入点。默认完全不生效。
//
// 环境变量:
//   WEDB_FAULT_POINT=wal_append_before 等
//   WEDB_FAULT_ACTION=error|kill9
//
// error: 在故障点返回失败（由调用方决定如何清理）；
// kill9: 在实际故障点向当前进程发送 SIGKILL，用于模拟进程被强杀。
enum FaultAction {
    FaultAction_None = 0,
    FaultAction_Error,
    FaultAction_Kill9
};

FaultAction fault_action_for(const char *point);

// 返回 true 表示调用方应返回失败；kill9 会直接终止当前进程。
bool fault_inject(const char *point);

// 只处理 kill9，不接受 error。用于“提交/rename 已经发生”之后的位置。
void fault_kill9(const char *point);

} // namespace wedb

#endif

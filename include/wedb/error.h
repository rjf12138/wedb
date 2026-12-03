#ifndef __WEDB_ERROR_H__
#define __WEDB_ERROR_H__

namespace wedb {

// 公共错误码。内部仍使用 lsm/error_code.h 的宏作为别名。
enum ErrorCode {
    kOK = 0,              // 成功
    kIO = 200,            // 文件/目录/POSIX 操作失败
    kCorruption = 201,    // CRC、格式、WAL/SSTable/MANIFEST 损坏
    kNotFound = 202,      // key 不存在
    kInvalidArgument = 203, // 参数错误、空 key、超长 key/value
    kLocked = 204,        // DB 已被其它进程打开
    kUnsupported = 205,   // 未知格式版本/未实现特性
    kAlreadyExists = 206, // 重复创建/文件编号冲突
    kInternal = 207       // 内部状态错误
};

} // namespace wedb

#endif

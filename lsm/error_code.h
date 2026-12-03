#ifndef __ERROR_CODE_H__
#define __ERROR_CODE_H__

#include "wedb/error.h"

// 内部兼容宏；公共使用者应直接使用 wedb::ErrorCode。
#define ERROR_OK                            ::wedb::kOK
#define ERROR_Code_IO                       ::wedb::kIO
#define ERROR_Code_Corruption               ::wedb::kCorruption
#define ERROR_Code_NotFound                 ::wedb::kNotFound
#define ERROR_Code_InvalidArgument          ::wedb::kInvalidArgument
#define ERROR_Code_Locked                   ::wedb::kLocked
#define ERROR_Code_Unsupported              ::wedb::kUnsupported
#define ERROR_Code_AlreadyExists            ::wedb::kAlreadyExists
#define ERROR_Code_Internal                 ::wedb::kInternal

#endif

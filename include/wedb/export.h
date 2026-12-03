#ifndef __WEDB_EXPORT_H__
#define __WEDB_EXPORT_H__

#if defined(_WIN32) || defined(_WIN64)
    #if defined(WEDB_DLL_BUILD)
        #define WEDB_API __declspec(dllexport)
    #elif defined(WEDB_DLL)
        #define WEDB_API __declspec(dllimport)
    #else
        #define WEDB_API
    #endif
#elif defined(__GNUC__) && __GNUC__ >= 4
    #define WEDB_API __attribute__((visibility("default")))
#else
    #define WEDB_API
#endif

#endif

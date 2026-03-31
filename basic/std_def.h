#pragma once

// 默认定义LIB_API为空
#ifndef LIB_API
    #ifdef LIB_STATIC
        // 静态库不导出符号
        #define LIB_API
    #else
        // 动态库导出符号
        #ifdef _WIN32
            #ifdef LIB_DYNAMIC
                // Windows平台导出
                #define LIB_API __declspec(dllexport)
            #else
                // Windows平台导入
                #define LIB_API __declspec(dllimport)
            #endif
        #else
            // Linux/Unix平台使用visibility属性控制符号导出
            #define LIB_API __attribute__((visibility("default")))
        #endif
    #endif
#endif

// 定义局部符号（不导出）
#ifndef LIB_LOCAL
    #ifdef _WIN32
        #define LIB_LOCAL
    #else
        #define LIB_LOCAL __attribute__((visibility("hidden")))
    #endif
#endif
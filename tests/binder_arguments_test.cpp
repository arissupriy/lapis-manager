// SPDX-License-Identifier: MIT

#include "binder_arguments.h"

#include <cstdio>

int main()
{
    const auto valid = binderArguments(" demo.service ", "demo.IService", "12",
        "s:teks dengan spasi dan :\r\ni:-2147483648\nb:false\ns:\n", BinderResult::String);
    const std::vector<std::string> expected{
        "debug", "call", "demo.service", "demo.IService", "12",
        "s:teks dengan spasi dan :", "i:-2147483648", "b:false", "s:", "->", "s",
    };
    if (!valid || *valid != expected) {
        std::fputs("Unexpected Binder argument encoding\n", stderr);
        return 1;
    }
    for (const auto* arguments : {"b:yes", "i:2147483648", "i:", "s", "->\ns", "x:1"}) {
        if (binderArguments("demo.service", "demo.IService", "7", arguments, BinderResult::None)) {
            std::fputs("Invalid Binder argument accepted\n", stderr);
            return 1;
        }
    }
    if (binderArguments("demo.service", "demo.IService", "4294967296", {}, BinderResult::None) ||
        binderArguments("demo.service", "demo.IService", "0", {}, BinderResult::None) ||
        binderArguments("demo service", "demo.IService", "5", {}, BinderResult::None)) {
        std::fputs("Invalid Binder target accepted\n", stderr);
        return 1;
    }
}

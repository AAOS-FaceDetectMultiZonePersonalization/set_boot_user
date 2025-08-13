#pragma once
#include <androidfw/FileMap.h>

struct MemMapping : public ::android::FileMap {
    bool isValid() const { return getDataPtr() != nullptr; }
};



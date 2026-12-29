// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <algorithm>
#include <exception>
#include <string>

#include "ecflow/core/Serialization.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

namespace ecf {

template <typename T>
void do_restore(const std::string& fileName, const T& saved) {
    T restored;
    try {
        ecf::restore(fileName, restored);
    }
    catch (std::exception& e) {
        ECF_CHECK_MESSAGE(false, "Restore failed because: " << e.what());
    }
    ECF_CHECK_MESSAGE(saved == restored, "save and restored don't match for " << fileName << "\n");
}

template <typename T>
void doRestore(const std::string& fileName, const T& saved) {
    do_restore(fileName, saved);
    std::remove(fileName.c_str());
}

template <typename T>
void doSave(const std::string& fileName, const T& saved) {
    try {
        ecf::save(fileName, saved);
    }
    catch (std::exception& e) {
        ECF_CHECK_MESSAGE(false, "Save  failed because: " << e.what());
    }
}

template <typename T>
void doSave(const std::string& fileName) {
    T saved;
    doSave(fileName, saved);
}

template <typename T>
void doSaveAndRestore(const std::string& fileName, const T& saved) {
    doSave(fileName, saved);
    doRestore(fileName, saved);
}

template <typename T>
void doSaveAndRestore(const std::string& fileName) {
    T saved;
    doSaveAndRestore(fileName, saved);
}

} // namespace ecf

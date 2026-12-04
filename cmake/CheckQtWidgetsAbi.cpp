// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <QApplication>
#include <QSizePolicy>
#include <QWidget>
#include <sys/resource.h>

/// @brief Checks that Qt and the C++ compiler agree on the ABI of QWidget::sizePolicy().
/// @param[in] argc Number of command-line arguments.
/// @param[in] argv Command-line arguments, including the Qt platform to use.
/// @return Zero if the size policy round-trips, and non-zero if it does not.
int main(int argc, char** argv) {
    // A mismatched ABI can cause this process to segfault.
    const rlimit no_core_dump{0, 0};
    setrlimit(RLIMIT_CORE, &no_core_dump);

    QApplication application(argc, argv);
    QWidget widget;
    widget.setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Maximum);
    const auto policy = widget.sizePolicy();
    return policy.horizontalPolicy() == QSizePolicy::Minimum && policy.verticalPolicy() == QSizePolicy::Maximum ? 0 : 1;
}

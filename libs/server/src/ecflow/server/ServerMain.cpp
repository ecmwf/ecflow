// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>
#include <vector>

#include "ecflow/server/ServerStartup.hpp"

#ifdef ECF_AVISO
    #include "ecflow/service/aviso/AvisoBackend.hpp"
#endif

///
/// \brief The Server entrypoint
///
int main(int argc, char* argv[]) {
    return ecf::server_main(std::vector<std::string>(argv, argv + argc), [] {
#ifdef ECF_AVISO
        ecf::service::aviso::AvisoBackend::register_as_default();
#endif
    });
}

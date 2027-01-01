// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>
#include <unistd.h>

#include "AvailablePort.hpp"
#include "InvokeServer.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_ServerLoad)

///
/// @brief Verifies that the server load command creates a non-empty gnuplot data file, script and PNG image from the
///        server log, when gnuplot is installed.
///
ECF_TEST_CASE(test_server_load) {
    // Check if gnuplot is found on the path, on the RPM machines gnuplot not always installed
    std::string path_to_gnuplot = File::which("gnuplot");
    if (path_to_gnuplot.empty()) {
        std::cout << "Ignoring test since GNUplot was not found on $PATH" << std::endl;
        return;
    }

    // This will remove check pt and backup file before server start, to avoid the server from loading previous test
    // data
    InvokeServer invokeServer("Client:: ...test_server_load", AvailablePort{});
    ECF_REQUIREM(invokeServer.server_started(),
                 {"Server failed to start on ", invokeServer.host(), ":", invokeServer.port()});

    ClientInvoker theClient(invokeServer.host(), invokeServer.port());

    // add some text in log file, need at least 4 different time-stamps for plotting
    int load = 2;
    for (int i = 0; i < load; i++) {
        ECF_REQUIREM(theClient.delete_all() == 0,
                     {CtsApi::to_string(CtsApi::delete_node()), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.shutdownServer() == 0,
                     {CtsApi::shutdownServer(), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.haltServer() == 0, {CtsApi::haltServer(), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.restartServer() == 0,
                     {CtsApi::restartServer(), " should return 0\n", theClient.errorMsg()});
    }
    sleep(1); // need a time gap
    for (int i = 0; i < load; i++) {
        ECF_REQUIREM(theClient.delete_all() == 0,
                     {CtsApi::to_string(CtsApi::delete_node()), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.shutdownServer() == 0,
                     {CtsApi::shutdownServer(), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.haltServer() == 0, {CtsApi::haltServer(), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.restartServer() == 0,
                     {CtsApi::restartServer(), " should return 0\n", theClient.errorMsg()});
    }
    sleep(1); // need a time gap
    for (int i = 0; i < load; i++) {
        ECF_REQUIREM(theClient.delete_all() == 0,
                     {CtsApi::to_string(CtsApi::delete_node()), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.shutdownServer() == 0,
                     {CtsApi::shutdownServer(), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.haltServer() == 0, {CtsApi::haltServer(), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.restartServer() == 0,
                     {CtsApi::restartServer(), " should return 0\n", theClient.errorMsg()});
    }
    sleep(1); // need a time gap
    for (int i = 0; i < load; i++) {
        ECF_REQUIREM(theClient.delete_all() == 0,
                     {CtsApi::to_string(CtsApi::delete_node()), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.shutdownServer() == 0,
                     {CtsApi::shutdownServer(), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.haltServer() == 0, {CtsApi::haltServer(), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.restartServer() == 0,
                     {CtsApi::restartServer(), " should return 0\n", theClient.errorMsg()});
    }

    // Now generate gnuplot files.
    ECF_REQUIREM(theClient.server_load() == 0,
                 {CtsApi::server_load_arg(),
                  " should return 0 server not started, or connection refused\n",
                  theClient.errorMsg()});

    // Check files were created
    Host the_host(invokeServer.host());
    std::string gnuplot_dat_file    = the_host.prefix_host_and_port(invokeServer.port(), "gnuplot.dat");
    std::string gnuplot_script_file = the_host.prefix_host_and_port(invokeServer.port(), "gnuplot.script");
    std::string gnuplot_png_file    = the_host.prefix_host_and_port(invokeServer.port(), "png");

    ECF_REQUIREM(fs::exists(gnuplot_dat_file),
                 {CtsApi::server_load_arg(), " failed file(", gnuplot_dat_file, ") not generated"});
    ECF_REQUIREM(fs::exists(gnuplot_script_file),
                 {CtsApi::server_load_arg(), " failed file(", gnuplot_script_file, ") not generated"});
    ECF_REQUIREM(fs::exists(gnuplot_png_file),
                 {CtsApi::server_load_arg(), " failed file(", gnuplot_png_file, ") not generated"});

    ECF_REQUIREM(fs::file_size(gnuplot_dat_file) != 0,
                 {"Expected file(", gnuplot_dat_file, ") to have file size > 0  "});
    ECF_REQUIREM(fs::file_size(gnuplot_script_file) != 0,
                 {"Expected file(", gnuplot_script_file, ") to have file size > 0  "});
    ECF_REQUIREM(fs::file_size(gnuplot_png_file) != 0,
                 {"Expected file(", gnuplot_png_file, ") to have file size > 0  "});

    // remove generated gnuplot files.
    fs::remove(gnuplot_dat_file);
    fs::remove(gnuplot_script_file);
    fs::remove(gnuplot_png_file);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()

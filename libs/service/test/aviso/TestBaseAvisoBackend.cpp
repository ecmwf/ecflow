// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/service/aviso/BaseAvisoBackend.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

namespace {

class FakeBackend : public ecf::service::aviso::BaseAvisoBackend {
public:
    void subscribe(const ecf::service::aviso::AvisoSubscribe& request) override { path = request.path(); }

    std::vector<ecf::service::aviso::AvisoResponse> drain() override {
        return {ecf::service::aviso::AvisoNotification{"mars", 1, "{}", "null"}};
    }

    std::string path;
};

///
/// @brief Unregisters any backend factory when going out of scope, so that each test case starts afresh.
///
struct BackendGuard
{
    ~BackendGuard() { ecf::service::aviso::register_backend({}); }
};

} // namespace

ECF_TEST_SUITE(U_Aviso)

ECF_TEST_SUITE(T_BaseAvisoBackend)

///
/// @brief Verifies that no Aviso backend can be made when no factory is registered.
///
ECF_TEST_CASE(no_backend_is_available_by_default) {
    using namespace ecf::service::aviso;

    ECF_CHECK(make_backend() == nullptr);
}

///
/// @brief Verifies that make_backend uses the registered factory, and that the backend made receives subscriptions and
///        gives responses.
///
ECF_TEST_CASE(can_create_backend_from_registered_factory) {
    using namespace ecf::service::aviso;

    BackendGuard guard;
    register_backend([]() { return std::make_unique<FakeBackend>(); });

    auto backend = make_backend();
    ECF_REQUIRE(backend != nullptr);

    backend->subscribe(AvisoSubscribe{"/s/f/t:a", "{}", "http://aviso:8000", 0, ""});
    ECF_CHECK_EQUAL(dynamic_cast<FakeBackend&>(*backend).path, "/s/f/t:a");

    auto responses = backend->drain();
    ECF_REQUIRE_EQUAL(responses.size(), 1u);
    ECF_CHECK(std::holds_alternative<AvisoNotification>(responses.front()));
}

///
/// @brief Verifies that each call to make_backend gives a different Aviso backend.
///
ECF_TEST_CASE(each_backend_is_a_new_instance) {
    using namespace ecf::service::aviso;

    BackendGuard guard;
    register_backend([]() { return std::make_unique<FakeBackend>(); });

    auto first  = make_backend();
    auto second = make_backend();
    ECF_CHECK(first.get() != second.get());
}

///
/// @brief Verifies that no Aviso backend can be made after the registered factory is replaced by an empty one.
///
ECF_TEST_CASE(can_unregister_factory) {
    using namespace ecf::service::aviso;

    register_backend([]() { return std::make_unique<FakeBackend>(); });
    register_backend({});

    ECF_CHECK(make_backend() == nullptr);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()

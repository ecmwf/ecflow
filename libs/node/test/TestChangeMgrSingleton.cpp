// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "ecflow/node/AbstractObserver.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

class MyObserver : public AbstractObserver {
public:
    explicit MyObserver(Defs* defs)
        : update_count_(0),
          defs_(defs),
          node_(nullptr) {
        defs->attach(this);
    }
    explicit MyObserver(Node* node)
        : update_count_(0),
          defs_(nullptr),
          node_(node) {
        node->attach(this);
    }

    ~MyObserver() override {
        /* std::cout << "~MyObserver()\n"; */
        if (defs_) {
            defs_->detach(this);
        }
        if (node_) {
            node_->detach(this);
        }
    }

    void update_start(const Node*, const std::vector<ecf::Aspect::Type>&) override {}
    void update_start(const Defs*, const std::vector<ecf::Aspect::Type>&) override {}

    void update(const Node*, const std::vector<ecf::Aspect::Type>&) override { update_count_++; }
    void update(const Defs*, const std::vector<ecf::Aspect::Type>&) override { update_count_++; }

    /// After this call, the node will be deleted, hence observers must *NOT* use the pointers
    void update_delete(const Node* node) override {
        // std::cout << "update_delete(const Node* node)\n";
        const_cast<Node*>(node)->detach(this);
    }
    void update_delete(const Defs* defs) override {
        // std::cout << "update_delete(const Defs* node)\n";
        const_cast<Defs*>(defs)->detach(this);
    }

    int update_count() const { return update_count_; }

private:
    int update_count_;
    Defs* defs_;
    Node* node_;
};

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_ChangeMgrSingleton)

///
/// @brief Verifies that an observer of definitions, and one of each node, receives exactly one update for each
///        notification.
///
ECF_TEST_CASE(test_change_mgr_singleton) {
    {
        defs_ptr theDefs = Defs::create();

        {
            // ensure defs pointer out-lives the observer
            MyObserver defs_obs(theDefs.get());

            std::vector<ecf::Aspect::Type> aspects;
            theDefs->notify(aspects);
            theDefs->notify(aspects);
            theDefs->notify(aspects);
            theDefs->notify(aspects);
            theDefs->notify(aspects);
            ECF_CHECKM(defs_obs.update_count() == 5, "Expected 5 update");
        }

        theDefs.reset();
    }

    {
        // **** Note using node_ptr can extend the life of the Node, hence we use scoping ***
        auto* theDefs = new Defs;
        std::vector<MyObserver*> obs_vec;
        {
            {
                suite_ptr suite = theDefs->add_suite("suite1");
                family_ptr fam  = suite->add_family("family");
                fam->add_task("t1");
            }

            // get all nodes and observer them.
            auto nodes = ecf::get_all_nodes(*theDefs);

            // Need to make sure life time of observer is greater than Node tree
            for (auto node : nodes) {
                obs_vec.push_back(new MyObserver(node));
            }

            // Do some updates
            std::vector<ecf::Aspect::Type> aspects;
            for (auto i : nodes) {
                i->notify(aspects);
                i->notify(aspects);
            }
            for (auto& i : obs_vec) {
                ECF_CHECKM(i->update_count() == 2, "Expected 2 updates");
            }

            // delete observers
            for (auto& i : obs_vec) {
                delete i;
            }
        }

        // make sure no node_ptr are in scope as they can *delay*
        // the destructor to the end of the scope, and hence affect this test
        delete theDefs;
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()

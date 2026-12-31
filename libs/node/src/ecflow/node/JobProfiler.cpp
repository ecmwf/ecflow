// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/node/JobProfiler.hpp"

#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Log.hpp"
#include "ecflow/core/chrono/Chrono.hpp"
#include "ecflow/node/JobsParam.hpp"
#include "ecflow/node/Task.hpp"

using namespace ecf;

// Connection and client timeout issues can be replicated  by adding
//   - sleep(1) in EcfFile , i.e when creating the job output
//

static size_t task_threshold_ = Ecf::TASK_THRESHOLD();

namespace ecf {

// =================================================================================
JobProfiler::JobProfiler(Task* node, JobsParam& jobsParam, size_t threshold)
    : node_(node),
      jobsParam_(jobsParam),
      start_time_(ecf::Instant::utc_now_microseconds()),
      threshold_(threshold) {
    // If job generation takes longer than the time to *reach* next_poll_time_, then time out.
    // Hence we start out with 60 seconds, and time for job generation should decrease. Until reset back to 60
    // Should allow greater child/user command communication.
    if (!jobsParam_.next_poll_time().is_unset() && start_time_ >= jobsParam_.next_poll_time()) {
        jobsParam_.set_timed_out_of_job_generation(start_time_);
    }
}

JobProfiler::~JobProfiler() {
    if (node_) {
        auto duration     = ecf::Instant::utc_now_microseconds() - start_time_;
        size_t time_taken = duration.total_milliseconds();

        // When testing we set submitJobsInterval to < 0
        if (jobsParam_.submitJobsInterval() < 0) {
            time_taken = threshold_ + 1;
        }

        if (time_taken > threshold_) {
            log(Log::WAR,
                MESSAGE("Job generation for task " << node_->absNodePath() << " took " << time_taken
                                                   << "ms, Exceeds ECF_TASK_THRESHOLD(" << threshold_ << "ms)"));
            node_->get_flag().set(ecf::Flag::THRESHOLD);
        }
    }
}

void JobProfiler::set_task_threshold(size_t threshold) {
    task_threshold_ = threshold;
}
size_t JobProfiler::task_threshold() {
    return task_threshold_;
}

} // namespace ecf

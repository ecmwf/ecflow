// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>

#include <pybind11/stl_bind.h>

#include "ecflow/attribute/AutoArchiveAttr.hpp"
#include "ecflow/attribute/AutoCancelAttr.hpp"
#include "ecflow/attribute/ClockAttr.hpp"
#include "ecflow/attribute/CronAttr.hpp"
#include "ecflow/attribute/DateAttr.hpp"
#include "ecflow/attribute/DayAttr.hpp"
#include "ecflow/attribute/GenericAttr.hpp"
#include "ecflow/attribute/LateAttr.hpp"
#include "ecflow/attribute/NodeAttr.hpp"
#include "ecflow/attribute/Permissions.hpp"
#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/attribute/QueueAttr.hpp"
#include "ecflow/attribute/RepeatAttr.hpp"
#include "ecflow/attribute/TimeAttr.hpp"
#include "ecflow/attribute/TodayAttr.hpp"
#include "ecflow/attribute/Variable.hpp"
#include "ecflow/attribute/VerifyAttr.hpp"
#include "ecflow/attribute/Zombie.hpp"
#include "ecflow/attribute/ZombieAttr.hpp"
#include "ecflow/node/Attr.hpp"
#include "ecflow/node/AutoRestoreAttr.hpp"
#include "ecflow/node/AvisoAttr.hpp"
#include "ecflow/node/Expression.hpp"
#include "ecflow/node/Flag.hpp"
#include "ecflow/node/InLimit.hpp"
#include "ecflow/node/JobCreationCtrl.hpp"
#include "ecflow/node/Limit.hpp"
#include "ecflow/node/MirrorAttr.hpp"
#include "ecflow/python/DefsDoc.hpp"
#include "ecflow/python/ExportCollections.hpp"
#include "ecflow/python/NodeAttrDoc.hpp"
#include "ecflow/python/PermissionsUtil.hpp"
#include "ecflow/python/PythonBinding.hpp"
#include "ecflow/python/PythonUtil.hpp"
#include "ecflow/python/Trigger.hpp"

PYBIND11_MAKE_OPAQUE(std::vector<ecf::Flag::Type>)
PYBIND11_MAKE_OPAQUE(std::vector<Zombie>)

namespace {

// JobCreationCtrl

///
/// @brief Construct a default JobCreationCtrl instance.
///
/// @return The newly created JobCreationCtrl.
///
job_creation_ctrl_ptr JobCreationCtrl_make() {
    return std::make_shared<JobCreationCtrl>();
}

// ZombieAttr

///
/// @brief Construct a ZombieAttr from a zombie type, a list of child command types, and a control action.
///
/// @param zt The zombie type (e.g. user, path, ecf).
/// @param list A Python list of `Child::CmdType` values specifying which child commands the attribute applies to.
/// @param uc The control action to take on matching zombies.
/// @return The newly created ZombieAttr.
///
ZombieAttr ZombieAttr_make(ecf::Child::ZombieType zt, const py::list& list, ecf::ZombieCtrlAction uc) {

    int the_list_size = len(list);

    std::vector<ecf::Child::CmdType> vec;
    vec.reserve(the_list_size);

    for (int i = 0; i < the_list_size; ++i) {
        vec.push_back(list[i].cast<ecf::Child::CmdType>());
    }
    return ZombieAttr(zt, vec, uc);
}

///
/// @brief Construct a ZombieAttr with an explicit server lifetime.
///
/// @param zt The zombie type (e.g. user, path, ecf).
/// @param list A Python list of `Child::CmdType` values specifying which child commands the attribute applies to.
/// @param uc The control action to take on matching zombies.
/// @param life_time_in_server The lifetime of the zombie in the server, in seconds.
/// @return The newly created ZombieAttr.
///
ZombieAttr ZombieAttr_make_lifetime(ecf::Child::ZombieType zt,
                                    const py::list& list,
                                    ecf::ZombieCtrlAction uc,
                                    int life_time_in_server) {

    int the_list_size = len(list);

    std::vector<ecf::Child::CmdType> vec;
    vec.reserve(the_list_size);

    for (int i = 0; i < the_list_size; ++i) {
        vec.push_back(list[i].cast<ecf::Child::CmdType>());
    }
    return ZombieAttr(zt, vec, uc, life_time_in_server);
}

// Limit

///
/// @brief Return the set of node paths currently consuming tokens from the limit.
///
/// @param limit The limit to query.
/// @return A Python list of node path strings.
///
py::list Limit_node_paths(Limit* limit) {
    py::list list;
    const std::set<std::string>& paths = limit->paths();
    for (const auto& path : paths) {
        list.append(path);
    }
    return list;
}

// Queue

///
/// @brief Construct a QueueAttr from a name and a list of step values.
///
/// @param name The queue attribute name.
/// @param list A Python list of string step values for the queue.
/// @return The newly created QueueAttr.
///
QueueAttr QueueAttr_make(const std::string& name, const py::list& list) {
    std::vector<std::string> vec;
    py_list_to_str_vec(list, vec);
    return QueueAttr(name, vec);
}

// Generic

///
/// @brief Construct a GenericAttr from a name and a list of string values.
///
/// @param name The generic attribute name.
/// @param list A Python list of string values.
/// @return The newly created GenericAttr.
///
GenericAttr GenericAttr_make(const std::string& name, const py::list& list) {
    std::vector<std::string> vec;
    py_list_to_str_vec(list, vec);
    return GenericAttr(name, vec);
}

// Late

///
/// @brief Populate a LateAttr from keyword arguments.
///
/// Recognised keywords are `submitted`, `active`, and `complete`; each takes a
/// time-string value of the form `"HH:MM"` or `"+HH:MM"` (relative).
///
/// @param late The LateAttr to populate.
/// @param kwargs Keyword arguments mapping time-slot names to time strings.
///
void LateAttr_extract_from_kwargs(std::shared_ptr<ecf::LateAttr> late, const py::kwargs& kwargs) {

    for (const auto& entry : kwargs) {
        // 1. Extract the keyword argument name
        std::string first;
        if (auto found = py_extract<std::string>(entry.first); found) {
            first = found.value();
        }
        else if (auto found = py_extract<py::str>(entry.first); found) {
            first = found.value();
        }
        else {
            throw std::runtime_error("extract_late_keyword_arguments: keyword argument name expected to be a string");
        }

        // 1.a Ensure the keyword argument is an expected value
        static const std::vector valid_keywords = {"submitted", "active", "complete"};
        if (find(valid_keywords.begin(), valid_keywords.end(), first) == valid_keywords.end()) {
            throw std::runtime_error("extract_late_keyword_arguments: keyword argument expected to be one of "
                                     "[submitted | active | complete]");
        }

        // 2. Extract keyword argument value
        std::string second;
        if (auto found = py_extract<std::string>(entry.second); found) {
            second = found.value();
        }
        else if (auto found = py_extract<py::str>(entry.second); found) {
            second = found.value();
        }
        else {
            throw std::runtime_error("extract_late_keyword_arguments: keyword argument value expected to be a string, "
                                     "ie Late(submitted='00:20',active='15:00',complete='+30:00')");
        }

        // 3. Convert the value to hour/min/relative, and set the Late attributes
        int hour      = 0;
        int min       = 0;
        bool relative = ecf::TimeSeries::getTime(second, hour, min);
        if (first == "submitted") {
            late->add_submitted(hour, min);
        }
        else if (first == "active") {
            late->add_active(hour, min);
        }
        else if (first == "complete") {
            late->add_complete(hour, min, relative);
        }
    }
}

///
/// @brief Construct a default, empty LateAttr.
///
/// @return The newly created LateAttr.
///
std::shared_ptr<ecf::LateAttr> LateAttr_make_default() {
    return std::make_shared<ecf::LateAttr>();
}

///
/// @brief Construct a LateAttr from keyword arguments.
///
/// Only keyword arguments are accepted; positional arguments are rejected.
/// Recognised keywords: `submitted`, `active`, `complete` (time strings, e.g. `"00:20"`, `"+30:00"`).
///
/// @param args Must be empty; positional arguments are not supported.
/// @param kwargs Time-slot keyword arguments (submitted, active, complete).
/// @return The newly created LateAttr.
///
std::shared_ptr<ecf::LateAttr> LateAttr_make(const py::args& args, const py::kwargs& kwargs) {
    int arg_count = len(args);
    if (arg_count > 0) {
        throw std::runtime_error("late_init: Late only expects keyword arguments, i.e. "
                                 "Late(submitted='00:20',active='15:00',complete='+30:00')");
    }
    auto late = std::make_shared<ecf::LateAttr>();
    LateAttr_extract_from_kwargs(late, kwargs);
    return late;
}

// AutoRestoreAttr

///
/// @brief Construct an AutoRestoreAttr from a list of node paths to restore.
///
/// @param list A Python list of absolute node path strings.
/// @return The newly created AutoRestoreAttr.
///
ecf::AutoRestoreAttr AutoRestoreAttr_make(const py::list& list) {
    std::vector<std::string> vec;
    py_list_to_str_vec(list, vec);
    return ecf::AutoRestoreAttr(vec);
}

// RepeatDateList

///
/// @brief Construct a RepeatDateList from a name and a list of date integers.
///
/// @param name The repeat variable name.
/// @param list A Python list of integer dates (in `YYYYMMDD` format).
/// @return The newly created RepeatDateList.
///
RepeatDateList RepeatDateList_make(const std::string& name, const py::list& list) {
    std::vector<int> vec;
    py_list_to_int_vec(list, vec);
    return RepeatDateList(name, vec);
}

// RepeatDateTimeList
RepeatDateTimeList RepeatDateTimeList_make(const std::string& name, const py::list& list) {
    std::vector<std::string> vec;
    py_list_to_str_vec(list, vec);

    std::vector<ecf::Instant> instants;
    for (auto entry : vec) {
        try {
            instants.emplace_back(ecf::repeat::parse_instant(entry));
        }
        catch (const std::runtime_error& e) {
            throw std::runtime_error("RepeatDateTimeList: list elements must be strings in yyyymmddTHHMMSS format");
        }
    }
    return RepeatDateTimeList(name, instants);
}
// RepeatEnumerated

///
/// @brief Construct a RepeatEnumerated from a name and a list of enumeration values.
///
/// @param name The repeat variable name.
/// @param list A Python list of string enumeration values.
/// @return The newly created RepeatEnumerated.
///
RepeatEnumerated RepeatEnumerated_make(const std::string& name, const py::list& list) {
    std::vector<std::string> vec;
    py_list_to_str_vec(list, vec);
    return RepeatEnumerated(name, vec);
}

// RepeatString

///
/// @brief Construct a RepeatString from a name and a list of string values.
///
/// @param name The repeat variable name.
/// @param list A Python list of string values to iterate over.
/// @return The newly created RepeatString.
///
RepeatString RepeatString_make(const std::string& name, const py::list& list) {
    std::vector<std::string> vec;
    py_list_to_str_vec(list, vec);
    return RepeatString(name, vec);
}

// Cron

///
/// @brief Populate a CronAttr from a dictionary of keyword arguments.
///
/// Recognised keys: `days_of_week`, `days_of_month`, `months`,
/// `last_week_days_of_the_month` (each a list of integers), and
/// `last_day_of_the_month` (a boolean).
///
/// @param cron The CronAttr to populate.
/// @param dict A Python dict mapping keyword names to their values.
///
void CronAttr_extract_kwargs(std::shared_ptr<ecf::CronAttr> cron, py::dict& dict) {
    for (auto entry : dict) {
        if (auto found_key = py_extract<py::str>(entry.first); found_key) {
            std::string key = found_key.value();

            if (auto found_value = py_extract<py::list>(entry.second); found_value) {
                std::vector<int> value;
                py_list_to_int_vec(found_value.value(), value);

                if (key == "days_of_week") {
                    cron->addWeekDays(value);
                }
                else if (key == "days_of_month") {
                    cron->addDaysOfMonth(value);
                }
                else if (key == "months") {
                    cron->addMonths(value);
                }
                else if (key == "last_week_days_of_the_month") {
                    cron->add_last_week_days_of_month(value);
                }
                else {
                    throw std::runtime_error(
                        "CronAttr_extract_kwargs: keyword arguments, expected [days_of_week | "
                        "last_week_days_of_the_month | days_of_month | months | last_day_of_the_month");
                }
            }
            else if (auto found_value = py_extract<py::bool_>(entry.second); found_value) {
                if (key == "last_day_of_the_month" && found_value.value()) {
                    cron->add_last_day_of_month();
                }
                else {
                    throw std::runtime_error(
                        "CronAttr_extract_kwargs: keyword arguments, expected [days_of_week | "
                        "last_week_days_of_the_month | days_of_month | months | last_day_of_the_month]");
                }
            }
            else {
                throw std::runtime_error("CronAttr_extract_kwargs: keyword arguments to be a list");
            }
        }
    }
}

///
/// @brief Construct a default, empty CronAttr.
///
/// @return The newly created CronAttr.
///
std::shared_ptr<ecf::CronAttr> CronAttr_make() {
    return std::make_shared<ecf::CronAttr>();
}

///
/// @brief Construct a CronAttr from a time-series string and optional keyword arguments.
///
/// @param ts A time-series string (e.g. `"10:00"`, `"00:30 23:30 00:30"`).
/// @param kwargs Optional keyword arguments for days/months (see `CronAttr_extract_kwargs`).
/// @return The newly created CronAttr.
///
std::shared_ptr<ecf::CronAttr> CronAttr_make_string_kwargs(const std::string& ts, py::kwargs& kwargs) {
    std::shared_ptr<ecf::CronAttr> cron = std::make_shared<ecf::CronAttr>(ts);
    CronAttr_extract_kwargs(cron, kwargs);
    return cron;
}

///
/// @brief Construct a CronAttr from a TimeSeries object and optional keyword arguments.
///
/// @param ts The time series defining when the cron fires.
/// @param kwargs Optional keyword arguments for days/months (see `CronAttr_extract_kwargs`).
/// @return The newly created CronAttr.
///
std::shared_ptr<ecf::CronAttr> CronAttr_make_timeseries_kwargs(const ecf::TimeSeries& ts, py::kwargs& kwargs) {
    std::shared_ptr<ecf::CronAttr> cron = std::make_shared<ecf::CronAttr>(ts);
    CronAttr_extract_kwargs(cron, kwargs);
    return cron;
}

///
/// @brief Construct a CronAttr from a TimeSeries object.
///
/// @param ts The time series defining when the cron fires.
/// @return The newly created CronAttr.
///
std::shared_ptr<ecf::CronAttr> CronAttr_make_timeseries(const ecf::TimeSeries& ts) {
    return std::make_shared<ecf::CronAttr>(ts);
}

///
/// @brief Set the days-of-week on the cron attribute.
///
/// @param cron The CronAttr to modify.
/// @param list A Python list of integers (0 = Sunday … 6 = Saturday).
///
void CronAttr_set_week_days(ecf::CronAttr* cron, const py::list& list) {
    std::vector<int> int_vec;
    py_list_to_int_vec(list, int_vec);
    cron->addWeekDays(int_vec);
}

///
/// @brief Set the last week-days-of-month on the cron attribute.
///
/// @param cron The CronAttr to modify.
/// @param list A Python list of integers (0 = Sunday … 6 = Saturday).
///
void CronAttr_set_last_week_days_of_month(ecf::CronAttr* cron, const py::list& list) {
    std::vector<int> int_vec;
    py_list_to_int_vec(list, int_vec);
    cron->add_last_week_days_of_month(int_vec);
}

///
/// @brief Set the days-of-month on the cron attribute.
///
/// @param cron The CronAttr to modify.
/// @param list A Python list of integers (1–31).
///
void CronAttr_set_days_of_month(ecf::CronAttr* cron, const py::list& list) {
    std::vector<int> int_vec;
    py_list_to_int_vec(list, int_vec);
    cron->addDaysOfMonth(int_vec);
}

///
/// @brief Set the cron to fire on the last day of the month.
///
/// @param cron The CronAttr to modify.
///
void CronAttr_set_last_day_of_the_month(ecf::CronAttr* cron) {
    cron->add_last_day_of_month();
}

///
/// @brief Set the months on the cron attribute.
///
/// @param cron The CronAttr to modify.
/// @param list A Python list of integers (1 = January … 12 = December).
///
void CronAttr_set_months(ecf::CronAttr* cron, const py::list& list) {
    std::vector<int> int_vec;
    py_list_to_int_vec(list, int_vec);
    cron->addMonths(int_vec);
}

///
/// @brief Set the time series on the cron attribute from a time-series string.
///
/// @param self The CronAttr to modify.
/// @param ts A time-series string (e.g. `"10:00"`, `"00:30 23:30 00:30"`).
///
void CronAttr_set_time_series(ecf::CronAttr* self, const std::string& ts) {
    self->addTimeSeries(ecf::TimeSeries::create(ts));
}

// Aviso

///
/// @brief Construct an AvisoAttr with the given name, listener, and optional connection parameters.
///
/// @param name The attribute name.
/// @param listener The Aviso listener configuration string.
/// @param url The Aviso server URL (defaults to `AvisoAttr::default_url`).
/// @param auth The path to the credentials file (defaults to `AvisoAttr::default_auth`).
/// @param collapse Whether a release consumes all the notifications received, instead of exactly one.
/// @param repeat Whether the task is requeued automatically each time it completes.
/// @return The newly created AvisoAttr.
///
ecf::AvisoAttr AvisoAttr_make(const std::string& name,
                              const std::string& listener,
                              const std::string& url,
                              const std::string& auth,
                              bool collapse,
                              bool repeat) {
    return ecf::AvisoAttr(nullptr, name, listener, url, 0, auth, "", collapse, repeat);
}

///
/// @brief Return a string representation of the AvisoAttr.
///
/// @param aviso The attribute to serialise.
/// @return A Python-friendly string representation.
///
std::string AvisoAttr_str(const ecf::AvisoAttr& aviso) {
    return ecf::to_python_string(aviso);
}

// Mirror

///
/// @brief Construct a MirrorAttr with the given name, path, and optional connection parameters.
///
/// @param name The attribute name.
/// @param path The absolute path of the mirrored node on the remote server.
/// @param host The remote server hostname (defaults to `MirrorAttr::default_remote_host`).
/// @param port The remote server port (defaults to `MirrorAttr::default_remote_port`).
/// @param polling The polling interval (defaults to `MirrorAttr::default_polling`).
/// @param ssl Whether to use SSL for the remote connection.
/// @param auth The authentication configuration (defaults to `MirrorAttr::default_remote_auth`).
/// @param propagate If true, the remote node state is propagated up the local node tree (default false).
/// @return The newly created MirrorAttr.
///
ecf::MirrorAttr MirrorAttr_make(const std::string& name,
                                const std::string& path,
                                const std::string& host    = ecf::MirrorAttr::default_remote_host,
                                const std::string& port    = ecf::MirrorAttr::default_remote_port,
                                const std::string& polling = ecf::MirrorAttr::default_polling,
                                bool ssl                   = false,
                                const std::string& auth    = ecf::MirrorAttr::default_remote_auth,
                                bool propagate             = false) {
    return ecf::MirrorAttr(nullptr, name, path, host, port, polling, ssl, auth, "", propagate);
}

///
/// @brief Return a string representation of the MirrorAttr.
///
/// @param mirror The attribute to serialise.
/// @return A Python-friendly string representation.
///
std::string MirrorAttr_str(const ecf::MirrorAttr& mirror) {
    return ecf::to_python_string(mirror);
}

// Permissions

///
/// @brief Returns the entries of a Permissions attribute, each in the form <user>:<letters>.
///
/// @param self The attribute.
/// @return The entries, sorted by user name, e.g. ["alice:rwxs", "bob:r"].
///
py::list Permissions_entries(const ecf::Permissions& self) {
    py::list entries;
    for (const auto& entry : self.entries()) {
        entries.append(PermissionsUtil::to_string(entry));
    }
    return entries;
}

///
/// @brief Returns the letters of the roles a Permissions attribute grants to a user, without the sticky flag.
///
/// @param self The attribute.
/// @param user The user name.
/// @return The letters in canonical order, e.g. "rwx", or None when the attribute does not list @p user.
///
py::object Permissions_roles(const ecf::Permissions& self, const std::string& user) {
    if (const auto* entry = self.find(user); entry) {
        return py::str(entry->roles.to_string());
    }
    return py::none();
}

///
/// @brief Returns whether the entry of a user is sticky.
///
/// @param self The attribute.
/// @param user The user name.
/// @return true when the attribute lists @p user with the sticky flag; false otherwise.
///
bool Permissions_sticky(const ecf::Permissions& self, const std::string& user) {
    const auto* entry = self.find(user);
    return entry && entry->sticky;
}

///
/// @brief Returns the string form of a Permissions attribute: its line in a definition file.
///
/// @param self The attribute.
/// @return The line, e.g. 'permissions [{"permissions":"rwx","user":"alice"}]'.
///
std::string Permissions_str(const ecf::Permissions& self) {
    return "permissions " + self.to_json();
}

///
/// @brief Returns the representation of a Permissions attribute, which recreates it.
///
/// @param self The attribute.
/// @return The representation, e.g. "Permissions('alice:rwx')", the value quoted as a Python string literal.
///
std::string Permissions_repr(const ecf::Permissions& self) {
    return "Permissions(" + py::repr(py::str(self.to_cli())).cast<std::string>() + ")";
}

} // namespace

void export_NodeAttr(py::module& m) {

    // Trigger & Complete are a thin wrapper over Expression, allowing to call:
    //
    //   Task("a").add(Trigger("a=1"),Complete("b=1"))
    //
    py::class_<Trigger, std::shared_ptr<Trigger>>(m, "Trigger", py::dynamic_attr(), DefsDoc::trigger())

        .def(py::init<std::string>())
        .def(py::init<PartExpression>())
        .def(py::init<py::list>())
        .def(py::init<std::string, bool>())
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &Trigger::expression)
        .def("get_expression", &Trigger::expression, "returns the trigger expression as a string");

    py::class_<Complete, std::shared_ptr<Complete>>(m, "Complete", py::dynamic_attr(), DefsDoc::trigger())

        .def(py::init<std::string>())
        .def(py::init<PartExpression>())
        .def(py::init<py::list>())
        .def(py::init<std::string, bool>())
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &Complete::expression)
        .def("get_expression", &Complete::expression, "returns the complete expression as a string");

    py::class_<PartExpression>(m, "PartExpression", py::dynamic_attr(), DefsDoc::part_expression_doc())

        .def(py::init<std::string>())
        .def(py::init<std::string, bool>())
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("get_expression",
             &PartExpression::expression,
             py::return_value_policy::reference,
             "returns the part expression as a string")
        .def("and_expr", &PartExpression::andExpr)
        .def("or_expr", &PartExpression::orExpr);

    py::class_<Expression, std::shared_ptr<Expression>>(m, "Expression", py::dynamic_attr(), DefsDoc::expression_doc())

        .def(py::init<std::string>())
        .def(py::init<PartExpression>())
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &Expression::expression)
        .def("get_expression", &Expression::expression, "returns the complete expression as a string")
        .def("add",
             &Expression::add,
             "Add a part expression, the second and subsequent part expressions must have 'and/or' set")
        .def_property_readonly("parts", &Expression::expr, "Returns a list of PartExpression's");

    py::enum_<ecf::Flag::Type>(m, "FlagType", py::dynamic_attr(), NodeAttrDoc::flag_type_doc())

        .value("force_abort", ecf::Flag::FORCE_ABORT)
        .value("user_edit", ecf::Flag::USER_EDIT)
        .value("task_aborted", ecf::Flag::TASK_ABORTED)
        .value("edit_failed", ecf::Flag::EDIT_FAILED)
        .value("jobcmd_failed", ecf::Flag::JOBCMD_FAILED)
        .value("killcmd_failed", ecf::Flag::KILLCMD_FAILED)
        .value("statuscmd_failed", ecf::Flag::STATUSCMD_FAILED)
        .value("no_script", ecf::Flag::NO_SCRIPT)
        .value("killed", ecf::Flag::KILLED)
        .value("status", ecf::Flag::STATUS)
        .value("late", ecf::Flag::LATE)
        .value("message", ecf::Flag::MESSAGE)
        .value("byrule", ecf::Flag::BYRULE)
        .value("queuelimit", ecf::Flag::QUEUELIMIT)
        .value("wait", ecf::Flag::WAIT)
        .value("locked", ecf::Flag::LOCKED)
        .value("zombie", ecf::Flag::ZOMBIE)
        .value("no_reque", ecf::Flag::NO_REQUE_IF_SINGLE_TIME_DEP)
        .value("archived", ecf::Flag::ARCHIVED)
        .value("restored", ecf::Flag::RESTORED)
        .value("threshold", ecf::Flag::THRESHOLD)
        .value("sigterm", ecf::Flag::ECF_SIGTERM)
        .value("not_set", ecf::Flag::NOT_SET)
        .value("log_error", ecf::Flag::LOG_ERROR)
        .value("checkpt_error", ecf::Flag::CHECKPT_ERROR)
        .value("remote_error", ecf::Flag::REMOTE_ERROR);

    py_finalize_enum(m, "FlagType");

    py::class_<ecf::Flag>(m, "Flag", py::dynamic_attr(), "Represents additional state associated with a Node.")

        .def(py::init<>())
        .def("__str__", &ecf::Flag::to_string)
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("is_set", &ecf::Flag::is_set, "Queries if a given flag is set")
        .def("set", &ecf::Flag::set, "Sets the given flag. Used in test only")
        .def("clear", &ecf::Flag::clear, "Clear the given flag. Used in test only")
        .def("reset", &ecf::Flag::reset, "Clears all flags. Used in test only")
        .def_static("list", &ecf::Flag::list, "Returns the list of all flag types. returns FlagTypeVec. Tests only")
        .def_static("type_to_string", &ecf::Flag::enum_to_string, "Convert type to a string. Tests only");

    py::bind_vector<std::vector<ecf::Flag::Type>>(m, "FlagTypeVec", py::dynamic_attr(), "Hold a list of flag types");

    py::class_<JobCreationCtrl, std::shared_ptr<JobCreationCtrl>>(
        m, "JobCreationCtrl", py::dynamic_attr(), DefsDoc::jobgenctrl_doc())

        .def(py::init(&JobCreationCtrl_make), DefsDoc::jobgenctrl_doc())
        .def("set_node_path",
             &JobCreationCtrl::set_node_path,
             "The node we want to check job creation for. If no node specified check all tasks")
        .def("set_dir_for_job_creation",
             &JobCreationCtrl::set_dir_for_job_creation,
             "Specify directory, for job creation")
        .def("set_verbose", &JobCreationCtrl::set_verbose, "Output each task as its being checked.")
        .def("is_verbose", &JobCreationCtrl::verbose, "Returns true if verbose mode is on, false otherwise")
        .def("get_dir_for_job_creation",
             &JobCreationCtrl::dir_for_job_creation,
             py::return_value_policy::reference,
             "Returns the directory set for job creation")
        .def("generate_temp_dir",
             &JobCreationCtrl::generate_temp_dir,
             "Automatically generated temporary directory for job creation. Directory written to stdout for "
             "information")
        .def("get_error_msg",
             &JobCreationCtrl::get_error_msg,
             py::return_value_policy::reference,
             "Returns an error message generated during checking of job creation");

    py::enum_<ecf::Child::ZombieType>(m, "ZombieType", py::dynamic_attr(), NodeAttrDoc::zombie_type_doc())

        .value("ecf", ecf::Child::ECF)
        .value("ecf_pid", ecf::Child::ECF_PID)
        .value("ecf_pid_passwd", ecf::Child::ECF_PID_PASSWD)
        .value("ecf_passwd", ecf::Child::ECF_PASSWD)
        .value("user", ecf::Child::USER)
        .value("path", ecf::Child::PATH);

    py_finalize_enum(m, "ZombieType");

    py::enum_<ecf::ZombieCtrlAction>(
        m, "ZombieUserActionType", py::dynamic_attr(), NodeAttrDoc::zombie_user_action_type_doc())

        .value("fob", ecf::ZombieCtrlAction::FOB)
        .value("fail", ecf::ZombieCtrlAction::FAIL)
        .value("remove", ecf::ZombieCtrlAction::REMOVE)
        .value("adopt", ecf::ZombieCtrlAction::ADOPT)
        .value("block", ecf::ZombieCtrlAction::BLOCK)
        .value("kill", ecf::ZombieCtrlAction::KILL);

    py_finalize_enum(m, "ZombieUserActionType");

    py::enum_<ecf::Child::CmdType>(m, "ChildCmdType", py::dynamic_attr(), NodeAttrDoc::child_cmd_type_doc())

        .value("init", ecf::Child::INIT)
        .value("event", ecf::Child::EVENT)
        .value("meter", ecf::Child::METER)
        .value("label", ecf::Child::LABEL)
        .value("wait", ecf::Child::WAIT)
        .value("queue", ecf::Child::QUEUE)
        .value("abort", ecf::Child::ABORT)
        .value("complete", ecf::Child::COMPLETE);

    py_finalize_enum(m, "ChildCmdType");

    py::enum_<ecf::Attr::Type>(m, "AttrType", py::dynamic_attr(), NodeAttrDoc::sortable_attribute_type_doc())

        .value("event", ecf::Attr::EVENT)
        .value("meter", ecf::Attr::METER)
        .value("label", ecf::Attr::LABEL)
        .value("limit", ecf::Attr::LIMIT)
        .value("variable", ecf::Attr::VARIABLE)
        .value("all", ecf::Attr::ALL);

    py_finalize_enum(m, "AttrType");

    py::class_<ZombieAttr>(m, "ZombieAttr", py::dynamic_attr(), NodeAttrDoc::zombie_doc())

        .def(py::init(&ZombieAttr_make))
        .def(py::init(&ZombieAttr_make_lifetime))
        .def("__str__", &ZombieAttr::toString)
        .def("__copy__", pyutil_copy_object<ZombieAttr>)
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("empty", &ZombieAttr::empty, "Return true if the attribute is empty")
        .def("zombie_type", &ZombieAttr::zombie_type, "Returns the :term:`zombie type`")
        .def("user_action", &ZombieAttr::action, "The automated action to invoke, when zombies arise")
        .def("zombie_lifetime",
             &ZombieAttr::zombie_lifetime,
             "Returns the lifetime in seconds of :term:`zombie` in the server")
        .def_property_readonly("child_cmds",
                               &ZombieAttr::child_cmds,
                               "The list of child commands. If empty action applies to all child cmds");

    constexpr const char* zombievec_doc = "Hold a list of zombies";

    {
        py::object zv_cls = py::bind_vector<std::vector<Zombie>>(m, "ZombieVec", py::dynamic_attr(), zombievec_doc);
        zv_cls.attr("__eq__") =
            py::cpp_function([](const py::object& self, const py::object& other) -> bool { return self.is(other); },
                             py::name("__eq__"),
                             py::is_method(zv_cls));
        zv_cls.attr("__ne__") =
            py::cpp_function([](const py::object& self, const py::object& other) -> bool { return !self.is(other); },
                             py::name("__ne__"),
                             py::is_method(zv_cls));
        zv_cls.attr("__hash__") = py::cpp_function(
            [](const py::object& self) -> py::ssize_t { return (py::ssize_t)(std::uintptr_t)self.ptr(); },
            py::name("__hash__"),
            py::is_method(zv_cls));
    }

    py::class_<Zombie>(m, "Zombie", py::dynamic_attr(), NodeAttrDoc::plain_zombie_doc())

        .def(py::init<>())
        .def("__str__", &Zombie::to_string)
        .def("__copy__", pyutil_copy_object<Zombie>)
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("empty", &Zombie::empty)
        .def("manual_user_action", &Zombie::manual_user_action)
        .def("fob", &Zombie::fob)
        .def("fail", &Zombie::fail)
        .def("adopt", &Zombie::adopt)
        .def("block", &Zombie::block)
        .def("remove", &Zombie::remove)
        .def("kill", &Zombie::kill)
        .def("type", &Zombie::type)
        .def("type_str", &Zombie::type_str)
        .def("last_child_cmd", &Zombie::last_child_cmd)
        .def("attr", &Zombie::attr, py::return_value_policy::reference)
        .def("calls", &Zombie::calls)
        .def("jobs_password", &Zombie::jobs_password, py::return_value_policy::reference)
        .def("path_to_task", &Zombie::path_to_task, py::return_value_policy::reference)
        .def("process_or_remote_id", &Zombie::process_or_remote_id, py::return_value_policy::reference)
        .def("user_cmd", &Zombie::user_cmd, py::return_value_policy::reference)
        .def("try_no", &Zombie::try_no)
        .def("duration", &Zombie::duration)
        .def("user_action", &Zombie::user_action)
        .def("user_action_str", &Zombie::user_action_str)
        .def("host", &Zombie::host, py::return_value_policy::reference)
        .def("allowed_age", &Zombie::allowed_age);

    py::class_<Variable>(m, "Variable", py::dynamic_attr(), NodeAttrDoc::variable_doc())

        .def(py::init(
            [](const std::string name, const std::string value) { return Variable::new_variable(name, value); }))
        .def(py::init([](const std::string name, const py::int_& value) {
            auto v = std::to_string(value.cast<int64_t>());
            return Variable::new_variable(name, v);
        }))
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def(py::self < py::self)
        .def("__str__", &Variable::toString)
        .def("__copy__", pyutil_copy_object<Variable>)
        .def("name", &Variable::name, py::return_value_policy::reference, "Return the variable name as string")
        .def(
            "value",
            [](const Variable& self) -> const std::string& { return self.value(); },
            py::return_value_policy::reference,
            "Return the variable value as a string")
        .def("empty",
             &Variable::empty,
             "Return true if the variable is empty. Used when returning a Null variable, from a find");

    py::class_<Label>(m, "Label", py::dynamic_attr(), NodeAttrDoc::label_doc())

        .def(py::init<std::string, std::string>())
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def(py::self < py::self)
        .def("__str__", &Label::toString)
        .def("__copy__", pyutil_copy_object<Label>)
        .def("name", &Label::name, py::return_value_policy::reference, "Return the :term:`label` name as string")
        .def("value",
             &Label::value,
             py::return_value_policy::reference,
             "Return the original :term:`label` value as string")
        .def("new_value", &Label::new_value, py::return_value_policy::reference, "Return the new label value as string")
        .def(
            "empty", &Label::empty, "Return true if the Label is empty. Used when returning a NULL Label, from a find");

    py::class_<Limit, std::shared_ptr<Limit>>(m, "Limit", py::dynamic_attr(), NodeAttrDoc::limit_doc())

        .def(py::init<std::string, int>())
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def(py::self < py::self)
        .def("__str__", &Limit::toString)
        .def("__copy__", pyutil_copy_object<Limit>)
        .def("name", &Limit::name, py::return_value_policy::reference, "Return the :term:`limit` name as string")
        .def("value", &Limit::value, "The :term:`limit` token value as an integer")
        .def("limit", &Limit::theLimit, "The max value of the :term:`limit` as an integer")
        .def("increment", &Limit::increment, "used for test only")
        .def("decrement", &Limit::decrement, "used for test only")
        .def("node_paths", &Limit_node_paths, "List of nodes(paths) that have consumed a limit");

    py::class_<InLimit>(m, "InLimit", py::dynamic_attr(), NodeAttrDoc::inlimit_doc())

        .def(py::init<>())
        .def(py::init<std::string>())
        .def(py::init<std::string, std::string>())
        .def(py::init<std::string, std::string, int>())
        .def(py::init<std::string, std::string, int, bool>())
        .def(py::init<std::string, std::string, int, bool, bool>())
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def(py::self < py::self)
        .def("__str__", &InLimit::toString)
        .def("__copy__", pyutil_copy_object<InLimit>)
        .def("name", &InLimit::name, py::return_value_policy::reference, "Return the :term:`inlimit` name as string")
        .def("path_to_node",
             &InLimit::pathToNode,
             py::return_value_policy::reference,
             "Path to the node that holds the limit, can be empty")
        .def("limit_this_node_only",
             &InLimit::limit_this_node_only,
             "Only this node is limited. i.e. typically Family or Suite")
        .def("limit_submission", &InLimit::limit_submission, "Limit submission only")
        .def("tokens", &InLimit::tokens, "The number of token to consume from the Limit");

    py::class_<Event>(m, "Event", py::dynamic_attr(), NodeAttrDoc::event_doc())

        .def(py::init<std::string>())
        .def(py::init<int, std::string>(), py::arg("number"), py::arg("name") = "")
        .def(py::init<int, std::string, bool>(),
             py::arg("number"),
             py::arg("name")          = "",
             py::arg("initial_state") = false)
        .def(py::init<std::string, bool>(), py::arg("name") = "", py::arg("initial_state") = false)
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def(py::self < py::self)
        .def("__str__", &Event::toString)
        .def("__copy__", pyutil_copy_object<Event>)
        .def("name",
             &Event::name,
             py::return_value_policy::reference,
             "Return the Events name as string. If number supplied name may be empty.")
        .def("number", &Event::number, "Return events number as a integer. If not specified return max integer value")
        .def("name_or_number", &Event::name_or_number, "Returns name or number as string")
        .def("value", &Event::value, "Return events current value")
        .def("initial_value",
             &Event::initial_value,
             "Return events initial value, This is value taken for begin/re-queue")
        .def(
            "empty", &Event::empty, "Return true if the Event is empty. Used when returning a NULL Event, from a find");

    py::class_<Meter>(m, "Meter", py::dynamic_attr(), NodeAttrDoc::meter_doc())

        .def(py::init<std::string, int, int, int>(),
             py::arg("name"),
             py::arg("min"),
             py::arg("max")          = std::numeric_limits<int>::max(),
             py::arg("color_change") = std::numeric_limits<int>::max())
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def(py::self < py::self)
        .def("__str__", &Meter::toString)
        .def("__copy__", pyutil_copy_object<Meter>)
        .def("name", &Meter::name, py::return_value_policy::reference, "Return the Meters name as string")
        .def("min", &Meter::min, "Return the Meters minimum value")
        .def("max", &Meter::max, "Return the Meters maximum value")
        .def("value", &Meter::value, "Return meters current value")
        .def("color_change", &Meter::colorChange, "returns the color change")
        .def(
            "empty", &Meter::empty, "Return true if the Meter is empty. Used when returning a NULL Meter, from a find");

    py::class_<QueueAttr>(m, "Queue", py::dynamic_attr(), NodeAttrDoc::queue_doc())

        .def(py::init<>())
        .def(py::init(&QueueAttr_make))
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def(py::self < py::self)
        .def("__str__", &QueueAttr::toString)
        .def("__copy__", pyutil_copy_object<QueueAttr>)
        .def("name", &QueueAttr::name, py::return_value_policy::reference, "Return the queue name as string")
        .def("value", &QueueAttr::value, "Return the queue current value as string")
        .def("index", &QueueAttr::index, "Return the queue current index as a integer")
        .def("empty",
             &QueueAttr::empty,
             "Return true if the Queue is empty. Used when returning a NULL Queue, from a find");

    py::class_<GenericAttr>(m, "Generic", py::dynamic_attr(), NodeAttrDoc::generic_doc())

        .def(py::init<>())
        .def(py::init(&GenericAttr_make))
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def(py::self < py::self)
        .def("__str__", &GenericAttr::to_string)
        .def("__copy__", pyutil_copy_object<GenericAttr>)
        .def("name", &GenericAttr::name, py::return_value_policy::reference, "Return the generic name as string")
        .def("empty",
             &GenericAttr::empty,
             "Return true if the Generic is empty. Used when returning a NULL Generic, from a find")
        .def_property_readonly("values", &GenericAttr::values, "The list of values for the generic");

    py::class_<DateAttr>(m, "Date", py::dynamic_attr(), NodeAttrDoc::date_doc())

        .def(py::init<int, int, int>()) // day,month,year
        .def(py::init<std::string>())
        .def(py::self == py::self)
        .def("__hash__", [](const py::object& self) { return py_hash(self); })
        .def(py::self < py::self)
        .def("__str__", &DateAttr::toString)
        .def("__copy__", pyutil_copy_object<DateAttr>)
        .def("day", &DateAttr::day, "Return the day. The range is 0-31, 0 means its wild-carded")
        .def("month", &DateAttr::month, "Return the month. The range is 0-12, 0 means its wild-carded")
        .def("year", &DateAttr::year, "Return the year, 0 means its wild-carded");

    py::enum_<DayAttr::Day_t>(m, "Days", py::dynamic_attr(), NodeAttrDoc::days_enum_doc())

        .value("sunday", DayAttr::SUNDAY)
        .value("monday", DayAttr::MONDAY)
        .value("tuesday", DayAttr::TUESDAY)
        .value("wednesday", DayAttr::WEDNESDAY)
        .value("thursday", DayAttr::THURSDAY)
        .value("friday", DayAttr::FRIDAY)
        .value("saturday", DayAttr::SATURDAY);

    py_finalize_enum(m, "Days");

    py::class_<DayAttr>(m, "Day", py::dynamic_attr(), NodeAttrDoc::day_doc())

        .def(py::init<DayAttr::Day_t>())
        .def(py::init<std::string>()) // constructor
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def(py::self < py::self)
        .def("__str__", &DayAttr::toString)
        .def("__copy__", pyutil_copy_object<DayAttr>)
        .def("day", &DayAttr::day, "Return the day as enumerator");

    py::class_<ecf::TimeAttr>(m, "Time", py::dynamic_attr(), NodeAttrDoc::time_doc())

        .def(py::init<ecf::TimeSlot, bool>(),
             py::arg("ts"),
             py::arg("relative") = false,
             "Initialize with a iTimeSlot and an optional relative flag")
        .def(py::init<int, int, bool>(),
             py::arg("hour"),
             py::arg("minute"),
             py::arg("relative") = false) // hour, minute, relative
        .def(py::init<ecf::TimeSeries>())
        .def(py::init<ecf::TimeSlot, ecf::TimeSlot, ecf::TimeSlot, bool>(),
             py::arg("start"),
             py::arg("finish"),
             py::arg("increment"),
             py::arg("relative") = false)
        .def(py::init<std::string>())
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &ecf::TimeAttr::toString)
        .def("__copy__", pyutil_copy_object<ecf::TimeAttr>)
        .def("time_series",
             &ecf::TimeAttr::time_series,
             py::return_value_policy::copy,
             "Return the Time attributes time series");

    py::class_<ecf::TodayAttr>(m, "Today", py::dynamic_attr(), NodeAttrDoc::today_doc())

        .def(py::init<ecf::TimeSlot, bool>(),
             py::arg("ts"),
             py::arg("relative") = false,
             "Initialize with a iTimeSlot and an optional relative flag")
        .def(py::init<int, int, bool>(),
             py::arg("hour"),
             py::arg("minute"),
             py::arg("relative") = false) // hour, minute, relative
        .def(py::init<ecf::TimeSeries>())
        .def(py::init<ecf::TimeSlot, ecf::TimeSlot, ecf::TimeSlot, bool>(),
             py::arg("start"),
             py::arg("finish"),
             py::arg("increment"),
             py::arg("relative") = false)
        .def(py::init<std::string>())
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &ecf::TodayAttr::toString)
        .def("__copy__", pyutil_copy_object<ecf::TodayAttr>)
        .def("time_series",
             &ecf::TodayAttr::time_series,
             py::return_value_policy::copy,
             "Return the Today's time series");

    py::class_<ecf::PersonaAttr>(m, "Persona", NodeAttrDoc::persona_doc())
        .def(py::init([](const std::string& user) { return ecf::PersonaAttr::create(user); }), py::arg("user"))
        .def("user", &ecf::PersonaAttr::user, py::return_value_policy::copy, "The name of the account")
        .def("__str__", &ecf::PersonaAttr::user)
        .def("__repr__", [](const ecf::PersonaAttr& persona) { return "Persona('" + persona.user() + "')"; })
        .def(py::self == py::self)
        .def("__hash__", [](const ecf::PersonaAttr& persona) { return std::hash<std::string>{}(persona.user()); })
        .def("__copy__", [](const ecf::PersonaAttr& persona) { return persona; });

    py::class_<ecf::LateAttr, std::shared_ptr<ecf::LateAttr>>(m, "Late", py::dynamic_attr(), NodeAttrDoc::late_doc())

        .def(py::init(&LateAttr_make_default))
        .def(py::init(&LateAttr_make))
        .def("submitted",
             &ecf::LateAttr::addSubmitted,
             "submitted(TimeSlot):The time node can stay :term:`submitted`. Submitted is always relative. If the node "
             "stays\n"
             "submitted longer than the time specified, the :term:`late` flag is set\n")
        .def("submitted",
             &ecf::LateAttr::add_submitted,
             "submitted(hour,minute) The time node can stay submitted. Submitted is always relative. If the node "
             "stays\n"
             "submitted longer than the time specified, the late flag is set\n")
        .def(
            "active",
            &ecf::LateAttr::add_active,
            "active(hour,minute): The time the node must become :term:`active`. If the node is still :term:`queued` or "
            ":term:`submitted`\n"
            "by the time specified, the late flag is set")
        .def("active",
             &ecf::LateAttr::addActive,
             "active(TimeSlot):The time the node must become :term:`active`. If the node is still :term:`queued` or "
             ":term:`submitted`\n"
             "by the time specified, the late flag is set")
        .def(
            "complete",
            &ecf::LateAttr::add_complete,
            "complete(hour,minute):The time the node must become :term:`complete`. If relative, time is taken from the "
            "time\n"
            "the node became :term:`active`, otherwise node must be :term:`complete` by the time given")
        .def("complete",
             &ecf::LateAttr::addComplete,
             "complete(TimeSlot): The time the node must become :term:`complete`. If relative, time is taken from the "
             "time\n"
             "the node became :term:`active`, otherwise node must be :term:`complete` by the time given")
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &ecf::LateAttr::toString)
        .def("__copy__", pyutil_copy_object<ecf::LateAttr>)
        .def("submitted",
             &ecf::LateAttr::submitted,
             py::return_value_policy::reference,
             "Return the submitted time as a TimeSlot")
        .def("active",
             &ecf::LateAttr::active,
             py::return_value_policy::reference,
             "Return the active time as a TimeSlot")
        .def("complete",
             &ecf::LateAttr::complete,
             py::return_value_policy::reference,
             "Return the complete time as a TimeSlot")
        .def("complete_is_relative",
             &ecf::LateAttr::complete_is_relative,
             "Returns a boolean where true means that complete is relative")
        .def("is_late", &ecf::LateAttr::isLate, "Return True if late");

    py::class_<ecf::AutoCancelAttr, std::shared_ptr<ecf::AutoCancelAttr>>(
        m, "Autocancel", py::dynamic_attr(), NodeAttrDoc::autocancel_doc())

        .def(py::init<int, int, bool>()) // hour, minute, relative
        .def(py::init<int>())            // days
        .def(py::init<ecf::TimeSlot, bool>())
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def(py::self < py::self)
        .def("__str__", &ecf::AutoCancelAttr::toString)
        .def("__copy__", pyutil_copy_object<ecf::AutoCancelAttr>)
        .def("time", &ecf::AutoCancelAttr::time, py::return_value_policy::copy, "returns cancel time as a TimeSlot")
        .def("relative", &ecf::AutoCancelAttr::relative, "Returns a boolean where true means the time is relative")
        .def("days", &ecf::AutoCancelAttr::days, "Returns a boolean true if time was specified in days");

    py::class_<ecf::AutoArchiveAttr, std::shared_ptr<ecf::AutoArchiveAttr>>(
        m, "Autoarchive", py::dynamic_attr(), NodeAttrDoc::autoarchive_doc())

        .def(py::init<int, int, bool, bool>())
        // hour, minute, relative, idle (idle: true is queued, aborted, or complete; false is completed)
        .def(py::init<int, bool>())
        // days, idle
        .def(py::init<ecf::TimeSlot, bool, bool>())
        // TimeSlot,relative,idle
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def(py::self < py::self)
        .def("__str__", &ecf::AutoArchiveAttr::toString)
        .def("__copy__", pyutil_copy_object<ecf::AutoArchiveAttr>)
        .def("time", &ecf::AutoArchiveAttr::time, py::return_value_policy::copy, "returns archive time as a TimeSlot")
        .def("relative", &ecf::AutoArchiveAttr::relative, "Returns a boolean where true means the time is relative")
        .def("days", &ecf::AutoArchiveAttr::days, "Returns a boolean true if time was specified in days")
        .def("idle",
             &ecf::AutoArchiveAttr::idle,
             "Returns a boolean true if archiving when idle, i.e queued,aborted,complete and time elapsed");

    py::class_<ecf::Permissions, std::shared_ptr<ecf::Permissions>>(
        m, "Permissions", py::dynamic_attr(), NodeAttrDoc::permissions_doc())

        .def(py::init([](const py::object& value) { return PermissionsUtil::from(value); }), py::arg("value"))
        .def(py::self == py::self)
        .def(py::self != py::self)
        .def("__hash__", [](const ecf::Permissions& self) { return static_cast<py::ssize_t>(self.hash()); })
        .def("__str__", &Permissions_str)
        .def("__repr__", &Permissions_repr)
        .def("__copy__", pyutil_copy_object<ecf::Permissions>)
        .def("entries", &Permissions_entries, NodeAttrDoc::permissions_entries_doc())
        .def("roles", &Permissions_roles, py::arg("user"), NodeAttrDoc::permissions_roles_doc())
        .def("sticky", &Permissions_sticky, py::arg("user"), NodeAttrDoc::permissions_sticky_doc())
        .def("to_cli", &ecf::Permissions::to_cli, NodeAttrDoc::permissions_to_cli_doc())
        .def("to_json", &ecf::Permissions::to_json, NodeAttrDoc::permissions_to_json_doc())
        .def("add_to",
             &PermissionsUtil::add_to,
             py::arg("nodes"),
             py::arg("replace") = false,
             NodeAttrDoc::permissions_add_to_doc());

    py::class_<ecf::AutoRestoreAttr, std::shared_ptr<ecf::AutoRestoreAttr>>(
        m, "Autorestore", py::dynamic_attr(), NodeAttrDoc::autorestore_doc())

        .def(py::init(&AutoRestoreAttr_make))
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &ecf::AutoRestoreAttr::toString)
        .def("__copy__", pyutil_copy_object<ecf::AutoRestoreAttr>)
        .def(
            "nodes_to_restore",
            [](const ecf::AutoRestoreAttr&) -> py::object {
                throw py::type_error("nodes_to_restore() is not supported in this binding");
            },
            "returns a list of nodes to be restored");

    py::class_<RepeatDate>(m, "RepeatDate", py::dynamic_attr(), NodeAttrDoc::repeat_date_doc())

        .def(py::init<std::string, int, int, int>(),
             py::arg("name"),
             py::arg("start"),
             py::arg("end"),
             py::arg("delta") = 1)
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &RepeatDate::toString)
        .def("__copy__", pyutil_copy_object<RepeatDate>)
        .def("name", &RepeatDate::name, py::return_value_policy::reference, "Return the name of the repeat.")
        .def("start", &RepeatDate::start, "Return the start date as an integer in yyyymmdd format")
        .def("end", &RepeatDate::end, "Return the end date as an integer in yyyymmdd format")
        .def("step",
             &RepeatDate::step,
             "Return the step increment. This is used to update the repeat, until end date is reached")
        .def("current_index",
             &RepeatDate::current_index,
             "Return the zero-based index of the current date position.\n"
             "Uses calendar-day (Julian-day) arithmetic so the result is correct\n"
             "even for sequences that cross month or year boundaries.")
        .def(
            "current_value",
            [](const RepeatDate& self) -> py::object {
                return py::cast(ecf::repeat::current_value_of<int>(self).value());
            },
            "Return the current date as an integer in yyyymmdd format.")
        .def("change",
             &RepeatDate::change,
             py::arg("value"),
             "Change the Repeat as --alter change repeat does: a plain value changes the current value; options "
             "(--begin, --end, --step, --current) change the given attributes together.");

    py::class_<RepeatDateTime>(m, "RepeatDateTime", py::dynamic_attr(), NodeAttrDoc::repeat_datetime_doc())

        .def(py::init([](const std::string& name, int start, int end, int delta) {
                 return RepeatDateTime(name, std::to_string(start), std::to_string(end), std::to_string(delta));
             }),
             py::arg("name"),
             py::arg("start"),
             py::arg("end"),
             py::arg("delta") = 1)
        .def(py::init([](const std::string& name,
                         const std::string& start,
                         const std::string& end,
                         const std::string& delta) { return RepeatDateTime(name, start, end, delta); }),
             py::arg("name"),
             py::arg("start"),
             py::arg("end"),
             py::arg("delta") = "24:00:00")
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &RepeatDateTime::toString)
        .def("__copy__", pyutil_copy_object<RepeatDateTime>)
        .def("change",
             &RepeatDateTime::change,
             py::arg("value"),
             "Change the Repeat as --alter change repeat does: a plain value changes the current value; options "
             "(--begin, --end, --step, --current) change the given attributes together.")
        .def("name", &RepeatDateTime::name, py::return_value_policy::reference, "Return the name of the repeat.")
        .def(
            "start", &RepeatDateTime::start, "Return the start date as an integer (i.e. seconds since 19700101T000000)")
        .def("end", &RepeatDateTime::end, "Return the end date as an integer (i.e. seconds since 19700101T000000)")
        .def("step",
             &RepeatDateTime::step,
             "Return the step increment (in seconds). This is used to update the repeat, until end instant is "
             "reached")
        .def("current_index",
             &RepeatDateTime::current_index,
             "Return the zero-based index of the current instant position:\n"
             "(seconds(current) - seconds(start)) / seconds(step).")
        .def(
            "current_value",
            [](const RepeatDateTime& self) -> py::object {
                return py::cast(ecf::repeat::current_value_of<std::string>(self).value());
            },
            "Return the current instant as a string in yyyymmddTHHMMSS format.");

    py::class_<RepeatDateList>(m, "RepeatDateList", py::dynamic_attr(), NodeAttrDoc::repeat_date_list_doc())

        .def(py::init<>())
        .def(py::init(&RepeatDateList_make))
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &RepeatDateList::toString)
        .def("__copy__", pyutil_copy_object<RepeatDateList>)
        .def("name", &RepeatDateList::name, py::return_value_policy::reference, "Return the name of the repeat.")
        .def("start", &RepeatDateList::start, "Return the start date as an integer in yyyymmdd format")
        .def("end", &RepeatDateList::end, "Return the end date as an integer in yyyymmdd format")
        .def("current_index",
             &RepeatDateList::current_index,
             "Return the zero-based index of the current date in the list.")
        .def(
            "current_value",
            [](const RepeatDateList& self) -> py::object {
                return py::cast(ecf::repeat::current_value_of<int>(self).value());
            },
            "Return the current date as an integer in yyyymmdd format.");

    py::class_<RepeatDateTimeList>(m, "RepeatDateTimeList", py::dynamic_attr(), NodeAttrDoc::repeat_datetimelist_doc())
        .def(py::init<>())
        .def(py::init(&RepeatDateTimeList_make))
        .def(py::self == py::self) // __eq__
        .def("__hash__", &py_hash)
        .def("__str__", &RepeatDateTimeList::toString)           // __str__
        .def("__copy__", pyutil_copy_object<RepeatDateTimeList>) // __copy__ uses copy constructor
        .def("name", &RepeatDateTimeList::name, py::return_value_policy::reference, "Return the name of the repeat.")
        .def("start", &RepeatDateTimeList::start, "Return the start instant as seconds since epoch")
        .def("end", &RepeatDateTimeList::end, "Return the end instant as seconds since epoch")
        .def("current_index",
             &RepeatDateTimeList::current_index,
             "Return the zero-based index of the current instant in the list.")
        .def(
            "current_value",
            [](const RepeatDateTimeList& self) -> py::object {
                return py::cast(ecf::repeat::current_value_of<std::string>(self).value());
            },
            "Return the current instant as a string in yyyymmddTHHMMSS format.");

    py::class_<RepeatInteger>(m, "RepeatInteger", py::dynamic_attr(), NodeAttrDoc::repeat_integer_doc())

        .def(py::init([](const std::string& name, int start, int end, int delta) {
                 RepeatInteger::validate(name, start, end, delta);
                 return RepeatInteger(name, start, end, delta);
             }),
             py::arg("name"),
             py::arg("start"),
             py::arg("end"),
             py::arg("delta") = 1)
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &RepeatInteger::toString)
        .def("__copy__", pyutil_copy_object<RepeatInteger>)
        .def("change",
             &RepeatInteger::change,
             py::arg("value"),
             "Change the Repeat as --alter change repeat does: a plain value changes the current value; options "
             "(--begin, --end, --step, --current) change the given attributes together.")
        .def("name", &RepeatInteger::name, py::return_value_policy::reference, "Return the name of the repeat.")
        .def("start", &RepeatInteger::start)
        .def("end", &RepeatInteger::end)
        .def("step", &RepeatInteger::step)
        .def("current_index",
             &RepeatInteger::current_index,
             "Return the zero-based index of the current value: (value - start) / step.")
        .def(
            "current_value",
            [](const RepeatInteger& self) -> py::object {
                return py::cast(ecf::repeat::current_value_of<int>(self).value());
            },
            "Return the current integer value.");

    // Create as shared because: we want to pass a Python list as part of the constructor,
    // and the only way make_constructor works is with a pointer.
    py::class_<RepeatEnumerated, std::shared_ptr<RepeatEnumerated>>(
        m, "RepeatEnumerated", py::dynamic_attr(), NodeAttrDoc::repeat_enumerated_doc())

        .def(py::init<>())
        .def(py::init(&RepeatEnumerated_make))
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &RepeatEnumerated::toString)
        .def("__copy__", pyutil_copy_object<RepeatEnumerated>)
        .def("name",
             &RepeatEnumerated::name,
             py::return_value_policy::reference,
             "Return the name of the :term:`repeat`.")
        .def("start", &RepeatEnumerated::start)
        .def("end", &RepeatEnumerated::end)
        .def("step", &RepeatEnumerated::step)
        .def("current_index",
             &RepeatEnumerated::current_index,
             "Return the zero-based index of the current enumeration value.")
        .def(
            "current_value",
            [](const RepeatEnumerated& self) -> py::object {
                return py::cast(ecf::repeat::current_value_of<std::string>(self).value());
            },
            "Return the enumeration string at the current index.");

    py::class_<RepeatString, std::shared_ptr<RepeatString>>(
        m, "RepeatString", py::dynamic_attr(), NodeAttrDoc::repeat_string_doc())

        .def(py::init<>())
        .def(py::init(&RepeatString_make))
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &RepeatString::toString)
        .def("__copy__", pyutil_copy_object<RepeatString>)
        .def("name", &RepeatString::name, py::return_value_policy::reference, "Return the name of the :term:`repeat`.")
        .def("start", &RepeatString::start)
        .def("end", &RepeatString::end)
        .def("step", &RepeatString::step)
        .def("current_index", &RepeatString::current_index, "Return the zero-based index into the string list.")
        .def(
            "current_value",
            [](const RepeatString& self) -> py::object {
                return py::cast(ecf::repeat::current_value_of<std::string>(self).value());
            },
            "Return the string at the current index.");

    py::class_<RepeatDay>(m, "RepeatDay", py::dynamic_attr(), NodeAttrDoc::repeat_day_doc())

        .def(py::init<int>(), py::arg("day") = 1)
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &RepeatDay::toString)
        .def("__copy__", pyutil_copy_object<RepeatDay>)
        .def("change",
             &RepeatDay::change,
             py::arg("value"),
             "Change the step as --alter change repeat does, with the option --step (e.g. \"--step 2\"); a "
             "plain value is ignored, a repeat day having no current value.")
        .def("current_index",
             &RepeatDay::current_index,
             "Return the step as an integer value (n.b. RepeatDay has no position concept; the step is its only "
             "numeric attribute).")
        .def(
            "current_value",
            [](const RepeatDay& self) -> py::object {
                return py::cast(ecf::repeat::current_value_of<int>(self).value());
            },
            "Return the step value as an integer value.");

    py::class_<Repeat>(m, "Repeat", py::dynamic_attr(), NodeAttrDoc::repeat_doc())

        .def(py::init<int>())
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &Repeat::toString)
        .def("__copy__", pyutil_copy_object<Repeat>)
        .def("empty", &Repeat::empty, "Return true if the repeat is empty.")
        .def("name",
             &Repeat::name,
             py::return_value_policy::reference,
             "The :term:`repeat` name, can be referenced in :term:`trigger` expressions")
        .def("start", &Repeat::start, "The start value of the repeat, as an integer")
        .def("end", &Repeat::end, "The last value of the repeat, as an integer")
        .def("step", &Repeat::step, "The increment for the repeat, as an integer")
        .def("value", &Repeat::last_valid_value, "The current value of the repeat as an integer")
        .def("current_index", &Repeat::current_index, "The current index of the repeat (as an integer)")
        .def(
            "current_value",
            [](const Repeat& self) -> py::object {
                if (auto found = ecf::repeat::current_value_as<int>(self); found.has_value()) {
                    return py::cast(found.value());
                }
                if (auto found = ecf::repeat::current_value_as<std::string>(self); found.has_value()) {
                    return py::cast(found.value());
                }
                else {
                    return py::none();
                }
            },
            "The current value of the repeat (as a string for RepeatDateTime, RepeatDateTimeList, RepeatEnumerated, "
            "RepeatString; as an integer for RepeatDate, RepeatDateList, RepeatInteger and RepeatDay)")
        .def("increment",
             &Repeat::increment,
             "Increment the repeat to the next value\n\n"
             "n.b. this modifies the in-memory local object only --it does not update the ecFlow server.");

    void (ecf::CronAttr::*CronAttr_set_time_series_timeseries)(const ecf::TimeSeries&) = &ecf::CronAttr::addTimeSeries;
    void (ecf::CronAttr::*CronAttr_set_time_series_timeslot_timeslot_timeslot)(
        const ecf::TimeSlot& s, const ecf::TimeSlot& f, const ecf::TimeSlot& i) = &ecf::CronAttr::addTimeSeries;

    py::class_<ecf::CronAttr, std::shared_ptr<ecf::CronAttr>>(m, "Cron", py::dynamic_attr(), NodeAttrDoc::cron_doc())

        .def(py::init(&CronAttr_make))
        .def(py::init(&CronAttr_make_string_kwargs))
        .def(py::init(&CronAttr_make_timeseries_kwargs))
        .def(py::init(&CronAttr_make_timeseries))
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &ecf::CronAttr::toString)
        .def("__copy__", pyutil_copy_object<ecf::CronAttr>)
        .def("set_week_days",
             &CronAttr_set_week_days,
             "Specifies days of week. Expects a list of integers, with integer range 0==Sun to 6==Sat")
        .def("set_last_week_days_of_the_month",
             &CronAttr_set_last_week_days_of_month,
             "Specifies last week days of the month. Expects a list of integers, with integer range 0==Sun to "
             "6==Sat")
        .def("set_days_of_month",
             &CronAttr_set_days_of_month,
             "Specifies days of the month. Expects a list of integers with integer range 1-31")
        .def("set_last_day_of_the_month", &CronAttr_set_last_day_of_the_month, "Set cron for the last day of the month")
        .def(
            "set_months", &CronAttr_set_months, "Specifies months. Expects a list of integers, with integer range 1-12")
        .def("set_time_series",
             &ecf::CronAttr::add_time_series,
             py::arg("hour"),
             py::arg("minute"),
             py::arg("relative") = false,
             "time_series(hour(int),minute(int),relative to suite start(bool=false)), Add a time slot")
        .def("set_time_series", CronAttr_set_time_series_timeseries, "Add a time series. This will never complete")
        .def("set_time_series",
             CronAttr_set_time_series_timeslot_timeslot_timeslot,
             "Add a time series. This will never complete")
        .def("set_time_series", &CronAttr_set_time_series, "Add a time series. This will never complete")
        .def("time", &ecf::CronAttr::time, py::return_value_policy::copy, "return cron time as a TimeSeries")
        .def("last_day_of_the_month",
             &ecf::CronAttr::last_day_of_the_month,
             "Return true if last day of month is enabled")
        .def_property_readonly("week_days", &ecf::CronAttr::week_days, "returns a integer list of week days")
        .def_property_readonly("last_week_days_of_the_month",
                               &ecf::CronAttr::last_week_days_of_month,
                               "returns a integer list of last week days of the month")
        .def_property_readonly(
            "days_of_month", &ecf::CronAttr::days_of_month, "returns a integer list of days of the month")
        .def_property_readonly("months", &ecf::CronAttr::months, "returns a integer list of months of the year");

    py::class_<VerifyAttr>(m, "Verify", py::dynamic_attr())

        .def(py::init<NState::State, int>()) // state, expected
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &VerifyAttr::toString)
        .def("__copy__", pyutil_copy_object<VerifyAttr>);

    py::class_<ClockAttr, std::shared_ptr<ClockAttr>>(m, "Clock", py::dynamic_attr(), NodeAttrDoc::clock_doc())

        .def(py::init<int, int, int, bool>(),
             py::arg("day"),
             py::arg("month"),
             py::arg("year"),
             py::arg("hybrid") = false) // day, month, year, hybrid
        .def(py::init<bool>(), py::arg("hybrid"))
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &ClockAttr::toString)
        .def("__copy__", pyutil_copy_object<ClockAttr>)
        .def("set_gain_in_seconds", &ClockAttr::set_gain_in_seconds, "Set the gain in seconds")
        .def("set_gain", &ClockAttr::set_gain, "Set the gain in hours and minutes")
        .def("day", &ClockAttr::day, "Returns the day as an integer, range 1-31")
        .def("month", &ClockAttr::month, "Returns the month as an integer, range 1-12")
        .def("year", &ClockAttr::year, "Returns the year as an integer, > 1400")
        .def("gain", &ClockAttr::gain, "Returns the gain as an long. This represents seconds")
        .def("positive_gain",
             &ClockAttr::positive_gain,
             "Returns a boolean, where true means that the gain is positive");

    py::class_<ecf::AvisoAttr>(m, "AvisoAttr", py::dynamic_attr(), NodeAttrDoc::aviso_doc())

        .def(py::init<>())
        .def(py::init(&AvisoAttr_make),
             py::arg("name"),
             py::arg("listener"),
             py::arg("url") = ecf::AvisoAttr::default_url,
             py::kw_only(),
             py::arg("auth")     = ecf::AvisoAttr::default_auth,
             py::arg("collapse") = false,
             py::arg("repeat")   = false)
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &AvisoAttr_str)
        .def("__copy__", pyutil_copy_object<ecf::AvisoAttr>)
        .def("name",
             &ecf::AvisoAttr::name,
             py::return_value_policy::reference,
             "Returns the name of the Aviso attribute")
        .def("listener",
             &ecf::AvisoAttr::listener,
             py::return_value_policy::reference,
             "Returns the Aviso listener configuration")
        .def("url",
             &ecf::AvisoAttr::url,
             py::return_value_policy::reference,
             "Returns the URL used to contact the Aviso server")
        .def("auth",
             &ecf::AvisoAttr::auth,
             py::return_value_policy::reference,
             "Returns the path to Authentication credentials used to contact the Aviso server")
        .def("collapse",
             &ecf::AvisoAttr::collapse,
             "Returns whether a release consumes all the notifications received, instead of exactly one")
        .def("repeat",
             &ecf::AvisoAttr::repeat,
             "Returns whether the task is requeued automatically each time it completes");

    py::class_<ecf::MirrorAttr>(m, "MirrorAttr", py::dynamic_attr(), NodeAttrDoc::mirror_doc())

        .def(py::init<>())
        .def(py::init(&MirrorAttr_make),
             py::arg("name"),
             py::arg("remote_path") = "%ECF_MIRROR_REMOTE_PATH%",
             py::arg("remote_host") = "%ECF_MIRROR_REMOTE_HOST%",
             py::arg("remote_port") = "%ECF_MIRROR_REMOTE_PORT%",
             py::arg("polling")     = "%ECF_MIRROR_REMOTE_POLLING%",
             py::arg("ssl")         = false,
             py::arg("auth")        = "%ECF_MIRROR_REMOTE_AUTH%",
             py::arg("propagate")   = false)
        .def(py::self == py::self)
        .def("__hash__", &py_hash)
        .def("__str__", &MirrorAttr_str)
        .def("__copy__", pyutil_copy_object<ecf::MirrorAttr>)
        .def("name",
             &ecf::MirrorAttr::name,
             py::return_value_policy::reference,
             "Returns the name of the Mirror attribute")
        .def("remote_path",
             &ecf::MirrorAttr::remote_path,
             py::return_value_policy::reference,
             "Returns the path on the remote ecFlow server")
        .def("remote_host",
             &ecf::MirrorAttr::remote_host,
             py::return_value_policy::reference,
             "Returns the host of the remote ecFlow server")
        .def("remote_port",
             &ecf::MirrorAttr::remote_port,
             py::return_value_policy::reference,
             "Returns the port of the remote ecFlow server")
        .def("ssl", &ecf::MirrorAttr::ssl, "Returns a boolean, where true means that SSL is enabled")
        .def("polling",
             &ecf::MirrorAttr::polling,
             "Returns the polling interval used to contact the remove ecFlow server")
        .def("auth",
             &ecf::MirrorAttr::auth,
             py::return_value_policy::reference,
             "Returns the path to Authentication credentials used to contact the remote ecFlow server")
        .def("propagate",
             &ecf::MirrorAttr::propagate,
             "Returns a boolean, where true means the Node state is propagated up the Node tree");
}

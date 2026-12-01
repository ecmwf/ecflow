// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

//! Round trip against a real server.
//!
//! Runs when `ECFLOW_SERVER` names an `ecflow_server` executable; the server
//! is started on a reserved port with a temporary `ECF_HOME` and stopped at
//! the end. When `ECFLOW_SERVER_REQUIRED` is set (e.g. on CI), a missing
//! `ECFLOW_SERVER` fails the tests instead of skipping them.

use std::fs::{File, OpenOptions};
use std::net::TcpListener;
use std::ops::Range;
use std::path::{Path, PathBuf};
use std::process::{Child, Command, Stdio};
use std::time::{Duration, Instant};

use ecflow::{
    CheckPtMode, Client, DefsStyle, Failure, NodeOrder, NodePersona, NodeState, PersonaRequest,
    Zombie,
};

struct Server {
    process: Child,
    port: u16,
    home: tempfile::TempDir,
    _port_lock: PortLock,
    http: bool,
}

impl Server {
    fn start() -> Option<Self> {
        Self::start_with_http(false)
    }

    fn start_with_http(http: bool) -> Option<Self> {
        let Some(executable) = std::env::var_os("ECFLOW_SERVER") else {
            assert!(
                std::env::var_os("ECFLOW_SERVER_REQUIRED").is_none(),
                "ECFLOW_SERVER_REQUIRED is set, but ECFLOW_SERVER does not name an ecflow_server executable"
            );
            return None;
        };
        let home = tempfile::tempdir().expect("temporary ECF_HOME");
        let port_lock = PortLock::reserve();
        let port = port_lock.port;
        let mut command = Command::new(executable);
        command.arg(format!("--port={port}"));
        if http {
            command.arg("--http");
        }
        let process = command
            .env("ECF_HOME", home.path())
            .env("ECF_PORT", port.to_string())
            .current_dir(home.path())
            .stdout(Stdio::null())
            .stderr(Stdio::null())
            .spawn()
            .expect("start ecflow_server");
        Some(Self {
            process,
            port,
            home,
            _port_lock: port_lock,
            http,
        })
    }

    fn client(&self) -> Client {
        let mut client = Client::with_host_port("localhost", self.port).expect("create client");
        if self.http {
            client.enable_http();
        }
        client.set_connect_timeout(Duration::from_secs(5));
        client.set_retry_connection_period(Duration::from_millis(500));
        client.set_connection_attempts(2);

        let deadline = Instant::now() + Duration::from_secs(30);
        while let Err(error) = client.ping() {
            assert!(
                Instant::now() < deadline,
                "server did not answer within 30 s: {error}"
            );
            std::thread::sleep(Duration::from_millis(500));
        }
        client
    }
}

/// The ports of the live servers of the tests of the crate.
const SERVER_PORTS: Range<u16> = 14000..14900;
/// The ports of the test of the reservation itself, apart from those of the live servers.
const RESERVATION_TEST_PORTS: Range<u16> = 14900..15000;

/// A port reserved for a test server, as the C++ and Python tests reserve
/// theirs: a `<port>.lock` file, created exclusively in the directory they
/// share (`ECF_PORT_LOCK_DIR`, by default the root of the ecFlow sources), and
/// a bind probe. Without the lock, two servers started at once, by the tests
/// run in parallel, may probe the same port: one then fails to bind, and its
/// client talks to the other. The tests of the crate use the ports 14000 to
/// 14999, which no other test uses, below the ephemeral range (from 32768) the
/// system hands out to outgoing connections: the live servers 14000 to 14899,
/// the test of the reservation itself the others. The lock is removed when
/// dropped.
struct PortLock {
    port: u16,
    path: PathBuf,
    _file: File,
}

impl PortLock {
    fn reserve() -> Self {
        let directory = std::env::var_os("ECF_PORT_LOCK_DIR").map_or_else(
            || Path::new(env!("CARGO_MANIFEST_DIR")).join("../../.."),
            PathBuf::from,
        );
        Self::reserve_in(&directory, SERVER_PORTS)
    }

    /// Reserves a port of `ports` with its lock in `directory`; any error other
    /// than an existing lock (a missing or read-only directory) fails at once.
    fn reserve_in(directory: &Path, ports: Range<u16>) -> Self {
        let range = format!("{}-{}", ports.start, ports.end - 1);
        for port in ports {
            let path = directory.join(format!("{port}.lock"));
            let file = match OpenOptions::new().write(true).create_new(true).open(&path) {
                Ok(file) => file,
                Err(error) if error.kind() == std::io::ErrorKind::AlreadyExists => {
                    continue; // reserved by another test
                }
                Err(error) => panic!("cannot create the port lock {}: {error}", path.display()),
            };
            if TcpListener::bind(("127.0.0.1", port)).is_ok() {
                return Self {
                    port,
                    path,
                    _file: file,
                };
            }
            let _ = std::fs::remove_file(&path);
        }
        panic!("no free port in {range}");
    }
}

impl Drop for PortLock {
    fn drop(&mut self) {
        let _ = std::fs::remove_file(&self.path);
    }
}

#[test]
fn port_locks_are_exclusive_and_released() {
    // Ports of their own, which no live server takes
    let directory = tempfile::tempdir().expect("lock directory");
    let first = PortLock::reserve_in(directory.path(), RESERVATION_TEST_PORTS);
    let second = PortLock::reserve_in(directory.path(), RESERVATION_TEST_PORTS);
    assert_ne!(
        first.port, second.port,
        "two reservations hold the same port"
    );
    assert!(first.path.exists() && second.path.exists());

    // Released when dropped, and reserved again
    let (port, path) = (first.port, first.path.clone());
    drop(first);
    assert!(!path.exists(), "the lock outlives its reservation");
    let third = PortLock::reserve_in(directory.path(), port..RESERVATION_TEST_PORTS.end);
    assert_eq!(third.port, port, "the released port is not reserved again");
    drop((second, third));

    // A busy port is skipped, its lock removed; reserved once free
    let busy = TcpListener::bind(("127.0.0.1", port)).expect("listen on the released port");
    let skipping = PortLock::reserve_in(directory.path(), port..RESERVATION_TEST_PORTS.end);
    assert_ne!(skipping.port, port, "a busy port is reserved");
    assert!(!path.exists(), "the lock of a busy port is left behind");
    drop((skipping, busy));
    let freed = PortLock::reserve_in(directory.path(), port..RESERVATION_TEST_PORTS.end);
    assert_eq!(freed.port, port, "the freed port is not reserved again");
    drop(freed);

    // A lock directory that cannot hold a lock fails, rather than reporting no free port
    let missing = directory.path().join("missing");
    let Err(failure) =
        std::panic::catch_unwind(|| PortLock::reserve_in(&missing, RESERVATION_TEST_PORTS))
    else {
        panic!("a missing lock directory gave a reservation");
    };
    let message = failure
        .downcast_ref::<String>()
        .map(String::as_str)
        .unwrap_or_default();
    assert!(message.contains("cannot create the port lock"), "{message}");
}

impl Drop for Server {
    fn drop(&mut self) {
        let _ = self.process.kill();
        let _ = self.process.wait();
    }
}

const DEFS: &str = "\
suite rust_test
  task t1
    meter progress 0 100 50
    label info \"\"
    event done
endsuite
";

#[test]
fn round_trip() {
    let Some(server) = Server::start() else {
        eprintln!("skipped: set ECFLOW_SERVER to an ecflow_server executable");
        return;
    };
    let mut client = server.client();

    let round_trip = client.ping().expect("ping");
    assert!(round_trip > Duration::ZERO, "{round_trip:?}");
    assert!(
        client
            .server_version()
            .expect("server version")
            .starts_with(env!("CARGO_PKG_VERSION")),
        "server version differs from the library version"
    );
    assert_ne!(client.stats().expect("stats"), "");

    client.load_defs_text(DEFS, true).expect("load defs");
    server_error_codes(&mut client);

    let defs = client.get_defs_text(DefsStyle::Defs).expect("get defs");
    assert!(defs.contains("suite rust_test"), "{defs}");

    let file = server.home.path().join("rust_test.def");
    std::fs::write(&file, DEFS).expect("write defs file");
    let script_dir = server.home.path().join("rust_test");
    std::fs::create_dir_all(&script_dir).expect("script directory");
    std::fs::write(script_dir.join("t1.ecf"), "echo %ECF_NAME%\n").expect("write script");
    let file = file.to_str().expect("utf-8 path");
    client.load_defs_file(file, true).expect("load defs file");
    client
        .replace_file("/rust_test/t1", file, true, true)
        .expect("replace from file");

    client.sync_local(false).expect("sync");
    assert!(client.in_sync());
    assert!(!client.news_local().expect("news"));
    let held = client.defs_text(DefsStyle::Defs).expect("held defs");
    assert!(held.contains("suite rust_test"), "{held}");
    client.set_auto_sync(true);
    assert!(client.is_auto_sync_enabled());
    client.set_auto_sync(false);
    client.reset();
    assert!(client.defs_text(DefsStyle::Defs).is_err());
    assert!(client.wait_for_server_reply(Duration::from_secs(5)));

    assert_eq!(client.suites().expect("suites"), ["rust_test"]);

    // A fresh server starts halted and answers child commands with "blocked"
    // until it is restarted. The dummy job password is then accepted for any
    // task without zombie checks.
    client.restart_server().expect("restart");
    client.set_child_timeout(Duration::from_secs(10));
    client.set_child_path("/rust_test/t1");
    client.set_child_password("_DJP_");
    client.set_child_pid("1");
    client.set_child_try_no(1);
    client.child_meter("progress", 42).expect("meter");
    client.child_label("info", "hello").expect("label");
    client.child_event("done", true).expect("event");
    client.set_child_init_add_vars([("RUST_VAR", "1")]);
    client.set_child_complete_del_vars(["RUST_VAR"]);
    client.child_init().expect("init");
    assert_eq!(
        client
            .query("variable", "/rust_test/t1", "RUST_VAR", false)
            .expect("variable added at init"),
        "1"
    );
    client.child_complete().expect("complete");
    assert!(
        client
            .query("variable", "/rust_test/t1", "RUST_VAR", false)
            .is_err(),
        "variable removed at complete"
    );

    let state = client.get_defs_text(DefsStyle::State).expect("get state");
    assert!(state.contains("42"), "{state}");
    assert!(state.contains("hello"), "{state}");

    // The server answered, so no transport failure is recorded.
    let error = client
        .delete(["/no_such_suite"], false)
        .expect_err("unknown path");
    assert_eq!(error.failure(), Failure::None, "{error}");
    assert!(error.message().contains("Could not find node"), "{error}");

    // Suspended, the suite can be begun without the server submitting t1.
    node_commands(&mut client);
    script_commands(&mut client);
    client.resume(["/rust_test"]).expect("resume");
    handle_dropped_with_client(&server, &mut client);
    server_commands(&mut client);
}

/// Failed requests carry the machine-readable code of the server error, the
/// error of each failed child of a group, or no code for a local failure.
fn server_error_codes(client: &mut Client) {
    let missing_file = client
        .get_file("/rust_test/t1", "kill", 100)
        .expect_err("missing kill output");
    assert_eq!(missing_file.code(), Some(ecflow::FILE_UNAVAILABLE));
    assert!(
        missing_file
            .server_message()
            .is_some_and(|m| m.contains("kill output"))
    );
    assert_eq!(missing_file.failure(), Failure::None);
    assert!(missing_file.group_errors().is_none());

    let unknown_node = client
        .get_file("/missing_node", "jobout", 100)
        .expect_err("unknown node");
    assert_eq!(unknown_node.code(), Some(ecflow::UNCLASSIFIED));
    assert!(
        unknown_node
            .server_message()
            .is_some_and(|m| m.contains("Cannot find node"))
    );

    let grouped = client
        .group("file /rust_test/t1 kill; file /missing_node job")
        .expect_err("group with two failing children");
    let entries = grouped.group_errors().expect("grouped server failures");
    assert_eq!(entries.len(), 2);
    assert_eq!(entries[0].code(), ecflow::FILE_UNAVAILABLE);
    assert_eq!(entries[1].code(), ecflow::UNCLASSIFIED);
    assert!(entries[0].message().contains("kill output"));
    assert!(grouped.code().is_none());
    assert!(grouped.server_message().is_none());

    client.ping().expect("successful request after errors");
    let invalid = client
        .get_file("/rust_test/t1", "not-a-file-type", 100)
        .expect_err("local file type validation");
    assert_eq!(invalid.code(), None);
    assert!(invalid.group_errors().is_none());
}

#[test]
fn http_server_error_codes() {
    let Some(server) = Server::start_with_http(true) else {
        eprintln!("skipped: set ECFLOW_SERVER to an ecflow_server executable");
        return;
    };
    let mut client = server.client();
    client
        .load_defs_text(DEFS, true)
        .expect("load defs over HTTP");
    let missing = client
        .get_file("/rust_test/t1", "kill", 100)
        .expect_err("missing kill output over HTTP command transport");
    assert_eq!(
        missing.code(),
        Some(ecflow::FILE_UNAVAILABLE),
        "{missing:?}"
    );
    assert!(missing.server_message().is_some());
}

/// A handle registered by a client is gone from the server once that client
/// is dropped.
fn handle_dropped_with_client(server: &Server, client: &mut Client) {
    let mut other = server.client();
    let handle = other.ch_register(false, ["rust_test"]).expect("register");
    let registered = |client: &mut Client| {
        client
            .ch_suites()
            .expect("handles")
            .iter()
            .any(|(h, _)| *h == handle)
    };
    assert!(registered(client));
    drop(other);
    assert!(!registered(client));
}

/// The node commands on the suspended suite.
fn node_commands(client: &mut Client) {
    client.suspend(["/rust_test"]).expect("suspend");
    let state = client.get_defs_text(DefsStyle::State).expect("get state");
    assert!(state.contains("suspended"), "{state}");
    client.begin_suite("rust_test", false).expect("begin");
    assert_eq!(client.check(["/rust_test"]).expect("check"), "");
    client
        .force_state(["/rust_test/t1"], NodeState::Complete, false, false)
        .expect("force state");
    client
        .force_event(["/rust_test/t1:done"], false)
        .expect("force event");
    assert_eq!(
        client
            .query("event", "/rust_test/t1", "done", false)
            .expect("query event"),
        "clear"
    );
    client.requeue(["/rust_test/t1"], "").expect("requeue");
    client
        .order("/rust_test/t1", NodeOrder::Top)
        .expect("order");
    client
        .free_trigger_dep(["/rust_test/t1"])
        .expect("free trigger");
    let history = client.edit_history("/rust_test/t1").expect("history");
    assert!(
        history.iter().any(|line| line.contains("--force")),
        "{history:?}"
    );
    assert_eq!(
        client
            .query("state", "/rust_test/t1", "", false)
            .expect("query state"),
        "queued"
    );
    client
        .alter(["/rust_test"], "add", "variable", "FOO", "bar")
        .expect("alter");
    assert_eq!(
        client
            .query("variable", "/rust_test", "FOO", false)
            .expect("query variable"),
        "bar"
    );
    client
        .sort_attributes(["/rust_test"], "variable", true)
        .expect("sort attributes");
    client.sync_local(false).expect("sync");
    assert!(client.in_sync());
    let held = client.defs_text(DefsStyle::Defs).expect("held defs");
    assert!(held.contains("FOO"), "{held}");
    assert!(!client.news_local().expect("news after sync"));
    client
        .alter(["/rust_test"], "change", "variable", "FOO", "baz")
        .expect("alter again");
    assert!(client.news_local().expect("news after alter"));
    let script = client
        .get_file("/rust_test/t1", "script", 100)
        .expect("script");
    assert!(script.contains("%ECF_NAME%"), "{script}");
}

/// The script commands on t1, whose script echoes its own path, and the
/// zombie listing, which is empty.
fn script_commands(client: &mut Client) {
    let editable = client
        .edit_script_edit("/rust_test/t1")
        .expect("script to edit");
    assert!(editable.contains("ECF_NAME"), "{editable}");
    let none: [&str; 0] = [];
    let script = client
        .edit_script_preprocess("/rust_test/t1", none)
        .expect("preprocess script");
    assert!(script.contains("echo %ECF_NAME%"), "{script}");
    let script = client
        .edit_script_preprocess("/rust_test/t1", ["echo %ECF_NAME% edited"])
        .expect("preprocess lines");
    assert!(script.contains("echo /rust_test/t1 edited"), "{script}");
    client
        .edit_script_submit(
            "/rust_test/t1",
            [("ECF_TRIES", "1")],
            ["echo %ECF_NAME%"],
            true,
            false,
        )
        .expect("make an alias without running it");
    assert_eq!(
        client
            .query("state", "/rust_test/t1/alias0", "", false)
            .expect("alias state"),
        "queued"
    );
    assert_eq!(client.zombie_get().expect("zombies"), Vec::<Zombie>::new());
}

/// The log and server commands, then the deletion of everything.
fn server_commands(client: &mut Client) {
    client.log_msg("hello from rust").expect("log msg");
    let log = client.get_log(Some(10)).expect("get log");
    assert!(log.contains("hello from rust"), "{log}");
    assert_ne!(client.get_log_path().expect("log path"), "");
    client.flush_log().expect("flush log");

    let handle = client.ch_register(false, ["rust_test"]).expect("register");
    assert!(handle > 0);
    assert_eq!(client.ch_handle(), handle);
    let handles = client.ch_suites().expect("handles");
    assert!(
        handles
            .iter()
            .any(|(h, suites)| *h == handle && suites == &["rust_test"]),
        "{handles:?}"
    );
    client.ch_auto_add(handle, true).expect("auto add");
    client
        .ch_remove(handle, ["rust_test"])
        .expect("remove suite");
    client.ch_add(handle, ["rust_test"]).expect("add suite");
    client.ch_drop(handle).expect("drop handle");
    client
        .zombie_remove(["/rust_test/t1"])
        .expect("zombie remove");

    client.checkpt().expect("checkpt");
    client
        .configure_checkpt(
            Some(CheckPtMode::Never),
            Some(Duration::from_secs(300)),
            None,
        )
        .expect("configure checkpt");
    client.stats_reset().expect("stats reset");
    client.debug_server_on().expect("debug on");
    client.debug_server_off().expect("debug off");

    client.halt_server().expect("halt");
    client.restart_server().expect("restart");
    client
        .group("halt=yes; restart; alter add variable GROUP_VAR 1 /rust_test")
        .expect("group");
    assert_eq!(
        client
            .query("variable", "/rust_test", "GROUP_VAR", false)
            .expect("group variable"),
        "1"
    );
    assert!(client.group("no_such_command").is_err());
    client.delete(["/rust_test/t1"], true).expect("delete node");
    client.delete_all(true).expect("delete all");
    assert_eq!(client.suites().expect("suites"), Vec::<String>::new());
}

#[test]
fn connection_refused_is_diagnosed() {
    let port = std::net::TcpListener::bind("127.0.0.1:0")
        .expect("bind a free port")
        .local_addr()
        .expect("local address")
        .port();
    let mut client = Client::with_host_port("localhost", port).expect("create client");
    client.set_connect_timeout(Duration::from_secs(2));
    client.set_retry_connection_period(Duration::from_millis(100));
    client.set_connection_attempts(1);

    let error = client.ping().expect_err("nothing listens");
    assert_eq!(error.failure(), Failure::ConnectionRefused, "{error}");
    assert_eq!(error.code(), None);
    assert!(error.group_errors().is_none());

    // A Persona request refused before it is sent reports no transport failure,
    // not that of the previous request
    let error = client
        .persona("/s", ecflow::PersonaRequest::Create("not a user"))
        .expect_err("an invalid name");
    assert!(error.message().contains("Invalid Persona"), "{error}");
    assert_eq!(error.failure(), Failure::None, "{error}");
}

#[test]
fn persona() {
    let Some(server) = Server::start() else {
        eprintln!("skipped: set ECFLOW_SERVER to an ecflow_server executable");
        return;
    };
    let mut client = server.client();
    client.load_defs_text(DEFS, true).expect("load defs");
    let read = |client: &mut Client, path: &str| {
        client
            .persona(path, PersonaRequest::Read)
            .expect("read")
            .expect("a read returns the Persona of the node")
    };
    let persona = |own: Option<&str>, effective: Option<&str>, origin: Option<&str>| NodePersona {
        persona: own.map(str::to_owned),
        effective: effective.map(str::to_owned),
        origin: origin.map(str::to_owned),
    };

    // No Persona on the path: the commands run as the server account
    assert_eq!(read(&mut client, "/rust_test/t1"), NodePersona::default());

    // The operations other than a read return nothing
    let created = client
        .persona("/rust_test", PersonaRequest::Create("alice"))
        .expect("create");
    assert_eq!(created, None);
    assert_eq!(
        read(&mut client, "/rust_test/t1"),
        persona(None, Some("alice"), Some("/rust_test"))
    );
    client
        .persona("/rust_test/t1", PersonaRequest::Create("bob"))
        .expect("create");
    assert_eq!(
        read(&mut client, "/rust_test/t1"),
        persona(Some("bob"), Some("bob"), Some("/rust_test/t1"))
    );
    let updated = client
        .persona("/rust_test/t1", PersonaRequest::Update("carol"))
        .expect("update");
    assert_eq!(updated, None);
    assert_eq!(
        read(&mut client, "/rust_test/t1"),
        persona(Some("carol"), Some("carol"), Some("/rust_test/t1"))
    );
    let removed = client
        .persona("/rust_test/t1", PersonaRequest::Remove)
        .expect("remove");
    assert_eq!(removed, None);
    assert_eq!(
        read(&mut client, "/rust_test/t1"),
        persona(None, Some("alice"), Some("/rust_test"))
    );

    // Refusals, which change nothing
    let error = client
        .persona("/rust_test", PersonaRequest::Create("bob"))
        .expect_err("a node with a Persona");
    assert!(error.message().contains("already has a Persona"), "{error}");
    for request in [PersonaRequest::Update("bob"), PersonaRequest::Remove] {
        let error = client
            .persona("/rust_test/t1", request)
            .expect_err("a node without a Persona");
        assert!(error.message().contains("has no Persona"), "{error}");
    }
    let error = client
        .persona("/rust_test/t1", PersonaRequest::Create("not a user"))
        .expect_err("an invalid name");
    assert!(error.message().contains("Invalid Persona"), "{error}");
    let error = client
        .persona("/no/such/node", PersonaRequest::Read)
        .expect_err("an unknown node");
    assert!(!error.message().is_empty());
    assert_eq!(
        read(&mut client, "/rust_test/t1"),
        persona(None, Some("alice"), Some("/rust_test"))
    );

    client
        .persona("/rust_test", PersonaRequest::Remove)
        .expect("remove");
    assert_eq!(read(&mut client, "/rust_test"), NodePersona::default());
}

#[test]
fn missing_required_server_fails() {
    // The round trip, run alone with ECFLOW_SERVER_REQUIRED and without
    // ECFLOW_SERVER, must fail rather than skip
    let status = Command::new(std::env::current_exe().expect("test executable"))
        .args(["--exact", "round_trip", "--test-threads=1"])
        .env_remove("ECFLOW_SERVER")
        .env("ECFLOW_SERVER_REQUIRED", "1")
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .status()
        .expect("run the round trip");
    assert!(
        !status.success(),
        "the round trip skipped without the required server"
    );
}
